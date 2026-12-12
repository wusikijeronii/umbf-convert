#include "umbf.hpp"
#include <acul/log.hpp>
#include <umbf/version.h>

namespace models
{
    bool umbf_root::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            type_sign = get_format_field(obj, "type");
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("info header deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    bool image::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            _signature = get_image_type(obj, "texture_type", false);
            if (_signature == 0) _signature = umbf::sign_block::image;
            if (!_serializer)
            {
                switch (_signature)
                {
                    case umbf::sign_block::image:
                        _serializer = acul::make_shared<i_path>(umbf::sign_block::format::image);
                        break;
                    case umbf::sign_block::atlas:
                        _serializer = acul::make_shared<atlas>();
                        break;
                    default:
                        throw acul::runtime_error("unsupported texture type");
                }
            }
            else LOG_INFO("texture already deserialized");
            return _serializer->deserialize_object(obj);
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("image deserialization error: %s", e.what());
            return false;
        }
    }

    bool i_path::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            _path = get_field<acul::string>(obj, "path");
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("i_path deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    bool atlas::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            _bytes_per_channel = get_field<int>(obj, "bytesPerChannel");
            _type = get_field<umbf::image_type>(obj, "format");
            for (const auto &image : get_field<rapidjson::Value::ConstArray>(obj, "images"))
            {
                acul::shared_ptr<i_path> texture = acul::make_shared<i_path>(umbf::sign_block::format::image);
                if (!texture->deserialize_object(image)) throw acul::runtime_error("failed to deserialize image");
                _images.push_back(texture);
            }
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("image atlas deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    bool material::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            for (const auto &texture : get_field<rapidjson::Value::ConstArray>(obj, "textures"))
            {
                u32 tex_type = get_format_field(texture, "type");
                acul::shared_ptr<umbf_root> asset;
                switch (tex_type)
                {
                    case umbf::sign_block::format::image:
                    {
                        acul::shared_ptr<image> textureAsset = acul::make_shared<image>();
                        if (textureAsset->deserialize_object(texture)) asset = textureAsset;
                        break;
                    }
                    case umbf::sign_block::format::target:
                    {
                        acul::shared_ptr<target> textureAsset = acul::make_shared<target>();
                        if (textureAsset->deserialize_object(texture)) asset = textureAsset;
                        break;
                    }
                    default:
                        LOG_ERROR("unsupported texture type: %x", tex_type);
                        return false;
                }
                if (asset) _textures.push_back(asset);
                else
                {
                    LOG_ERROR("failed to deserialize texture");
                    return false;
                }
            }
            parse_node_info(obj["albedo"], _albedo_node);
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("material deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    void material::parse_node_info(const rapidjson::Value &node_info, umbf::material_node &node)
    {
        node.rgb = get_field<amal::vec3>(node_info, "rgb");
        node.textured = get_field<bool>(node_info, "textured");
        if (node.textured) node.texture_id = get_field<int>(node_info, "texture_id");
    }

    bool mesh::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            _path = get_field<acul::string>(obj, "path");
            _mat_id = get_field<int>(obj, "mat_id", false);
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("mesh deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    bool scene::deserialize_meshes(const rapidjson::Value &obj)
    {
        for (auto &mesh : get_field<rapidjson::Value::ConstArray>(obj, "meshes"))
        {
            auto mesh_asset = acul::make_shared<struct mesh>();
            if (!mesh_asset->deserialize_object(mesh)) return false;
            _meshes.push_back(mesh_asset);
        }
        return true;
    }

    bool scene::deserialize_textures(const rapidjson::Value &obj)
    {
        for (const auto &texture : get_field<rapidjson::Value::ConstArray>(obj, "textures"))
        {
            u32 tex_type = get_format_field(texture, "type");
            acul::shared_ptr<umbf_root> asset;
            switch (tex_type)
            {
                case umbf::sign_block::format::image:
                {
                    acul::shared_ptr<image> image_asset = acul::make_shared<image>();
                    if (image_asset->deserialize_object(texture)) asset = image_asset;
                    break;
                }
                case umbf::sign_block::format::target:
                {
                    acul::shared_ptr<target> image_asset = acul::make_shared<target>();
                    if (image_asset->deserialize_object(texture)) asset = image_asset;
                    break;
                }
                default:
                    LOG_ERROR("unsupported image type: %d", tex_type);
                    return false;
            }
            if (asset) _textures.push_back(asset);
            else
            {
                LOG_ERROR("failed to deserialize image");
                return false;
            }
        }
        return true;
    }

    bool scene::deserialize_materials(const rapidjson::Value &obj)
    {
        for (const auto &material : get_field<rapidjson::Value::ConstArray>(obj, "materials"))
        {
            acul::string name = get_field<acul::string>(material, "name");
            u32 mat_type = get_format_field(material, "type");
            acul::shared_ptr<umbf_root> asset;
            switch (mat_type)
            {
                case umbf::sign_block::format::material:
                {
                    acul::shared_ptr<struct material> material_asset = acul::make_shared<struct material>();
                    if (material_asset->deserialize_object(material)) asset = material_asset;
                    break;
                }
                case umbf::sign_block::format::target:
                {
                    acul::shared_ptr<target> material_asset = acul::make_shared<target>();
                    if (material_asset->deserialize_object(material)) asset = material_asset;
                    break;
                }
                default:
                    LOG_ERROR("unsupported material type: %d", mat_type);
                    return false;
            }
            if (asset) _materials.emplace_back(name, asset);
            else
            {
                LOG_ERROR("failed to deserialize material: %s", name.c_str());
                return false;
            }
        }
        return true;
    }

    bool scene::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            if (!deserialize_meshes(obj)) return false;
            if (!deserialize_textures(obj)) return false;
            if (!deserialize_materials(obj)) return false;
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("asset scene deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    bool target::deserialize_object(const rapidjson::Value &obj)
    {
        try
        {
            _url = get_field<acul::string>(obj, "url");
            _header.vendor_sign = UMBF_VENDOR_ID;
            _header.vendor_version = UMBF_VERSION;
            _header.spec_version = UMBF_VERSION;
            _header.type_sign = get_format_field(obj, "target_type");
            _checksum = get_field<u64>(obj, "target_checksum", false);
            if (obj.HasMember("tag"))
            {
                if (!obj["tag"].IsUint()) throw acul::runtime_error("target tag must be a u32");
                _tag = obj["tag"].GetUint();
            }
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("target deserialization error: %s", e.what());
            return false;
        }
        return true;
    }

    acul::shared_ptr<umbf_root> library::parse_asset(const rapidjson::Value &obj, file_node &node)
    {
        u32 asset_type = get_format_field(obj, "type");
        switch (asset_type)
        {
            case umbf::sign_block::format::image:
            {
                acul::shared_ptr<image> asset = acul::make_shared<image>();
                if (!asset->deserialize_object(obj)) throw acul::runtime_error("failed to deserialize image asset");
                return asset;
            }
            case umbf::sign_block::format::material:
            {
                acul::shared_ptr<material> asset = acul::make_shared<material>();
                if (!asset->deserialize_object(obj)) throw acul::runtime_error("failed to deserialize material asset");
                return asset;
            }
            case umbf::sign_block::format::scene:
            {
                acul::shared_ptr<scene> scene_asset = acul::make_shared<scene>();
                if (!scene_asset->deserialize_object(obj))
                    throw acul::runtime_error("failed to deserialize scene asset");
                return scene_asset;
            }
            case umbf::sign_block::format::target:
            {
                acul::shared_ptr<target> target_asset = acul::make_shared<target>();
                if (!target_asset->deserialize_object(obj))
                    throw acul::runtime_error("failed to deserialize target asset");
                return target_asset;
            }
            case umbf::sign_block::format::library:
            {
                acul::shared_ptr<library> library_asset = acul::make_shared<library>();
                if (!library_asset->deserialize_object(obj))
                    throw acul::runtime_error("failed to deserialize library asset");
                return library_asset;
            }
            case umbf::sign_block::format::raw:
            {
                acul::shared_ptr<i_path> raw_asset = acul::make_shared<i_path>(umbf::sign_block::format::raw);
                if (!raw_asset->deserialize_object(obj)) throw acul::runtime_error("failed to deserialize raw asset");
                return raw_asset;
            }
            default:
                throw acul::runtime_error(acul::format("unsupported asset type: %x", asset_type));
        }
        return nullptr;
    }

    bool library::parse_file_tree(const rapidjson::Value &obj, file_node &node)
    {
        try
        {
            node.name = get_field<acul::string>(obj, "name");
            node.is_folder = get_field<bool>(obj, "isFolder", false);
            if (!node.is_folder)
            {
                if (!obj.HasMember("asset") || !obj["asset"].IsObject())
                    throw acul::runtime_error("missing 'asset' field");
                node.asset = parse_asset(obj["asset"], node);
                return true;
            }
            for (const auto &child : get_field<rapidjson::Value::ConstArray>(obj, "children"))
            {
                file_node child_node;
                if (parse_file_tree(child, child_node)) node.children.push_back(child_node);
                else throw acul::runtime_error("failed to parse file node: " + child_node.name);
            }
        }
        catch (const acul::std_exception &e)
        {
            LOG_ERROR("library deserialization error: %s", e.what());
            return false;
        }
        return true;
    }
} // namespace models
