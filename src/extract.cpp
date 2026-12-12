#include <acul/io/fs/file.hpp>
#include <acul/io/path.hpp>
#include <acul/log.hpp>
#include <aecl/image/export.hpp>
#include <aecl/scene/obj/export.hpp>
#include <inttypes.h>
#include <umbf/ext/image/image.hpp>
#include <umbf/ext/material/material.hpp>
#include <umbf/ext/scene/scene.hpp>
#include <umbf/umbf.hpp>

namespace
{
    template <typename T> acul::unique_ptr<T> find_block(const umbf::read_descriptor &file, u32 signature)
    {
        for (auto block = file.begin(); block != file.end(); ++block)
        {
            if (block->signature != signature) continue;
            auto value = umbf::get_block(block);
            if (!value || value->signature() != signature) return nullptr;
            return acul::unique_ptr<T>(static_cast<T *>(value.release()));
        }
        return nullptr;
    }

    aecl::asset read_resource(const umbf::read_descriptor &source, const umbf::header &header,
                              const umbf::block_range &range)
    {
        aecl::asset destination;
        destination.header = header;
        auto block = umbf::block_iterator(source, range.first_block);
        for (u32 index = 0u; index < range.block_count && block != source.end(); ++index, ++block)
            destination.blocks.push_back(umbf::get_block(block));
        return destination;
    }
} // namespace

bool extract_raw(const umbf::read_descriptor &file, const acul::string &output)
{
    auto block = file.begin();
    while (block != file.end() && block->signature != umbf::sign_block::raw) ++block;
    if (block == file.end())
    {
        LOG_ERROR("raw payload not found");
        return false;
    }
    return acul::fs::write_binary(output, block->data, block->size);
}

bool save_image(const acul::string &output, const umbf::image2d &image)
{
    assert(image.pixels);
    switch (aecl::image::get_type_by_extension(acul::get_extension(output)))
    {
        case aecl::image::type::bmp:
        {
            aecl::image::bmp::params bmp_params(image);
            return aecl::image::bmp::save(output, bmp_params);
        }
        case aecl::image::type::gif:
        {
            aecl::image::gif::params g_params({image});
            return aecl::image::gif::save(output, g_params);
        }
        case aecl::image::type::hdr:
        {
            aecl::image::hdr::params hdr_params(image);
            return aecl::image::hdr::save(output, hdr_params);
        }
        case aecl::image::type::jpeg:
        {
            aecl::image::jpeg::params jpeg_params(image);
            return aecl::image::jpeg::save(output, jpeg_params);
        }
        case aecl::image::type::openexr:
        {
            aecl::image::openexr::params open_exr_params({image});
            return aecl::image::openexr::save(output, open_exr_params, 2);
        }
        case aecl::image::type::png:
        {
            aecl::image::png::params png_params(image);
            return aecl::image::png::save(output, png_params, 1);
        }
        case aecl::image::type::targa:
        {
            aecl::image::targa::params targa_params(image);
            return aecl::image::targa::save(output, targa_params);
        }
        case aecl::image::type::tiff:
        {
            aecl::image::tiff::params tiff_params({image});
            return aecl::image::tiff::save(output, tiff_params, 1);
        }
        case aecl::image::type::webp:
        {
            aecl::image::webp::params webp_params(image);
            return aecl::image::webp::save(output, webp_params);
        }
        case aecl::image::type::umbf:
            LOG_ERROR("can't extract to self format");
            return false;
        default:
            LOG_ERROR("unsupported dst format: %s", output.c_str());
            return false;
    }
}

bool extract_image(const umbf::read_descriptor &file, const acul::string &output)
{
    auto image = find_block<umbf::image2d>(file, umbf::sign_block::image);
    if (!image)
    {
        LOG_ERROR("failed to find image meta");
        return false;
    }
    return save_image(output, *image);
}

bool extract_scene(const umbf::read_descriptor &file, const acul::string &output)
{
    auto objects = find_block<umbf::scene::object_list>(file, umbf::sign_block::objects_list);
    auto images = find_block<umbf::image_list>(file, umbf::sign_block::images_list);
    auto materials = find_block<umbf::material_list>(file, umbf::sign_block::materials_list);
    if (!objects || !images || !materials)
    {
        LOG_ERROR("failed to find scene meta");
        return false;
    }
    auto extension = acul::get_extension(output);
    aecl::scene::exporter *exporter;
    if (extension == ".obj")
    {
        auto *obj = acul::alloc<aecl::scene::obj::exporter>(output);
        obj->mesh_policy = aecl::scene::obj::export_mesh_policy::objects;
        exporter = obj;
    }
    else
    {
        return false;
    }

    exporter->mesh_flags = aecl::scene::mesh_export_flags::export_normals | aecl::scene::mesh_export_flags::export_uv;
    exporter->material_flags = aecl::scene::material_export_flags::texture_origin;
    const umbf::header object_header{file.file->vendor_sign, file.file->vendor_version, file.file->spec_version,
                                     umbf::sign_block::format::none};
    for (const auto &entry : objects->objects)
    {
        auto data = read_resource(file, object_header, entry);
        if (data.blocks.empty()) continue;
        exporter->objects.push_back(acul::move(data));
    }

    exporter->textures.reserve(images->images.size());
    for (const auto &entry : images->images)
        exporter->textures.push_back(read_resource(file, entry.header, entry.blocks));

    for (const auto &entry : materials->materials)
        exporter->materials.push_back(read_resource(file, entry.header, entry.blocks));

    bool success = exporter->save();
    if (!success) LOG_ERROR("failed to export scene: %s", exporter->error().c_str());
    acul::release(exporter);
    return success;
}

bool extract_library_node(umbf::library::node &node, const acul::path &parent, const umbf::read_descriptor &owner)
{
    acul::path path = parent / node.name;
    acul::string str = path.str();
    if (node.is_directory())
    {
        LOG_INFO("creating directory: %s", str.c_str());
        auto cdr = acul::fs::create_directory(str.c_str());
        if (cdr.state != ACUL_OP_SUCCESS)
        {
            LOG_ERROR("failed to create directory. error code: 0x%" PRIx64, static_cast<u64>(cdr));
            return false;
        }
        for (auto &child : node.children)
            if (!extract_library_node(child, path, owner)) return false;
    }
    else
    {
        LOG_INFO("extracting: %s", str.c_str());
        umbf::block_iterator block(owner, node.index);
        if (!block) return false;
        switch (block->signature)
        {
            case umbf::sign_block::raw:
                if (!acul::fs::write_binary(str, block->data, block->size)) return false;
                break;
            default:
            {
                if (!acul::fs::write_binary(str, block->data, block->size))
                {
                    LOG_ERROR("failed to save file: %s", str.c_str());
                    return false;
                }
            }
        }
    }
    return true;
}

bool extract_library(const umbf::read_descriptor &file, const acul::string &output)
{
    auto library = find_block<umbf::library>(file, umbf::sign_block::library);
    if (!library)
    {
        LOG_ERROR("failed to find library meta");
        return false;
    }
    if (library->file_tree.name.empty() || library->file_tree.name == ".")
    {
        for (auto &child : library->file_tree.children)
            if (!extract_library_node(child, output, file)) return false;
        return true;
    }
    return extract_library_node(library->file_tree, output, file);
}

bool extract_file(const acul::string &input, const acul::string &output)
{
    umbf::read_descriptor file;
    auto res = umbf::create_read_descriptor(input, file);
    if (!res.success())
    {
        LOG_ERROR("failed to load file. error code: 0x%" PRIx64, static_cast<u64>(res));
        return false;
    }
    bool ret = false;
    switch (file.file->type_sign)
    {
        case umbf::sign_block::format::raw:
            ret = extract_raw(file, output);
            break;
        case umbf::sign_block::format::image:
            ret = extract_image(file, output);
            break;
        case umbf::sign_block::format::scene:
            ret = extract_scene(file, output);
            break;
        case umbf::sign_block::format::library:
            ret = extract_library(file, output);
            break;
        default:
            LOG_ERROR("unsupported file type: %x", file.file->type_sign);
            break;
    }
    umbf::close_read_descriptor(file);
    if (!ret) LOG_ERROR("failed to extract file: %s", input.c_str());
    return ret;
}
