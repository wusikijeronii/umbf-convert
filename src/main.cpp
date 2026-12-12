#include <acul/io/path.hpp>
#include <acul/log.hpp>
#include <args.hxx>
#include <umbf/ext/image/image.hpp>
#include <umbf/ext/material/material.hpp>
#include <umbf/ext/scene/scene.hpp>
#include <umbf/log.hpp>
#include <umbf/umbf.hpp>
#include "convert.hpp"
#include "extract.hpp"
#include "show.hpp"

enum class args_command
{
    none,
    show,
    extract,
    convert
};

enum class convert_format
{
    raw,
    json,
    image,
    scene
};

struct args_t
{
    args_command command = args_command::none;
    acul::string input, output, work_dir;
    bool compressed = false;
    bool recursive = false;
    convert_format format = convert_format::raw;
};

void parse_show_command(args_t &args, args::Subparser &parser)
{
    args::HelpFlag help(parser, "help", "Show help", {'h', "help"});
    args::ValueFlag<std::string> input(parser, "path", "Input file", {'i', "input"}, args::Options::Required);
    parser.Parse();
    args.input = args::get(input).c_str();
}

void parse_extract_command(args_t &args, args::Subparser &parser)
{
    args::HelpFlag help(parser, "help", "Show help", {'h', "help"});
    args::ValueFlag<std::string> input(parser, "path", "Input file", {'i', "input"}, args::Options::Required);
    args::ValueFlag<std::string> output(parser, "path", "Output file", {'o', "output"}, args::Options::Required);
    parser.Parse();
    args.input = args::get(input).c_str();
    args.output = args::get(output).c_str();
}

void parse_convert_command(args_t &args, args::Subparser &parser)
{
    args::HelpFlag help(parser, "help", "Show help", {'h', "help"});
    args::ValueFlag<std::string> input(parser, "path", "Input file", {'i', "input"}, args::Options::Required);
    args::ValueFlag<std::string> format(parser, "raw|json|image|scene", "File format", {"format"},
                                        args::Options::Required);
    args::ValueFlag<std::string> output(parser, "path", "Output file", {'o', "output"}, args::Options::Required);
    args::ValueFlag<std::string> work_dir(parser, "path", "Base directory for resource paths", {"work-dir"});
    args::Flag compressed(parser, "compressed", "Compressed", {"compressed"});
    args::Flag recursive(parser, "recursive", "Recursive directory import", {'R', "recursive"});
    parser.Parse();
    args.input = args::get(input).c_str();
    args.output = args::get(output).c_str();
    std::string values[] = {"raw", "json", "image", "scene"};
    auto it = std::find(std::begin(values), std::end(values), args::get(format));
    if (it == std::end(values)) throw args::ValidationError("Invalid format");
    args.format = static_cast<convert_format>(std::distance(std::begin(values), it));
    args.work_dir = work_dir ? acul::string(args::get(work_dir).c_str()) : acul::path(args.input).parent_path().str();
    args.compressed = args::get(compressed);
    args.recursive = args::get(recursive);
}

bool parse_args(int argc, char **argv, args_t &args)
{
    args::ArgumentParser parser("umbf-convert");
    args::Group commands(parser, "Commands:", args::Group::Validators::Xor);
    args::Command show(commands, "show", "Show UMBF file info",
                       [&](args::Subparser &parser) { parse_show_command(args, parser); });
    args::Command extract(commands, "extract", "Extract UMBF file",
                          [&](args::Subparser &parser) { parse_extract_command(args, parser); });
    args::Command convert(commands, "convert", "Convert UMBF file",
                          [&](args::Subparser &parser) { parse_convert_command(args, parser); });

    args::HelpFlag help(parser, "help", "Show help", {'h', "help"});
    args::Flag version(parser, "version", "Show version", {'v', "version"}, args::Options::KickOut);

    try
    {
        parser.ParseCLI(argc, argv);
    }
    catch (const args::Help &)
    {
        acul::cout << parser;
        return true;
    }
    catch (const args::ParseError &e)
    {
        acul::cerr << e.what() << '\n';
        return false;
    }
    catch (const args::ValidationError &e)
    {
        acul::cerr << "Invalid usage.\nUse --help for usage information.\n";
        return false;
    }

    if (version)
    {
        acul::cout << "Version: 1.0.0\n";
        return true;
    }

    if (show) args.command = args_command::show;
    else if (extract) args.command = args_command::extract;
    else if (convert) args.command = args_command::convert;
    return true;
}

int main(int argc, char **argv)
{
    args_t args;
    if (!parse_args(argc, argv, args)) return 1;
    if (args.command == args_command::none) return 0;

    acul::task::service_dispatch sd;
    sd.run();
    acul::log::log_service *log_service = acul::alloc<acul::log::log_service>();
    sd.register_service(log_service);
    auto *app_log = log_service->add_logger<acul::log::console_logger>("app");
#ifdef NDEBUG
    log_service->level = acul::log::level::info;
#else
    log_service->level = acul::log::level::trace;
#endif
    app_log->set_pattern("%(message)\n");
    acul::log::set_default_logger(app_log);
    auto *umbf_log = log_service->add_logger<acul::log::console_logger>("umbf");
    umbf_log->set_pattern("[umbf] %(message)\n");
    umbf::attach_logger(log_service, umbf_log);
    umbf::registry::hashmap_resolver meta_resolver;
    umbf::insert_default_block_streams(meta_resolver);
    umbf::insert_image_streams(meta_resolver);
    umbf::insert_material_streams(meta_resolver);
    umbf::insert_scene_streams(meta_resolver);
    umbf::insert_default_segment_codecs(meta_resolver);
    umbf::insert_image_codecs(meta_resolver);
    umbf::registry::resolver = &meta_resolver;
    bool success = false;
    try
    {
        switch (args.command)
        {
            case args_command::show:
                success = show_file(args.input);
                break;
            case args_command::extract:
                success = extract_file(args.input, args.output);
                break;
            case args_command::convert:
            {
                u32 checksum = 0;
                switch (args.format)
                {
                    case convert_format::raw:
                    {
                        umbf::write_descriptor file;
                        if (convert_raw(args.input, args.compressed, args.recursive, file, args.output))
                            checksum = umbf::save_file(file, args.output) ? file.file->checksum : 0;
                        break;
                    }
                    case convert_format::image:
                    {
                        umbf::write_descriptor file;
                        if (convert_image(args.input, args.compressed, file, args.output))
                            checksum = umbf::save_file(file, args.output) ? file.file->checksum : 0;
                        break;
                    }
                    case convert_format::scene:
                        checksum = convert_scene(args.input, args.output, args.compressed);
                        break;
                    case convert_format::json:
                        checksum = convert_json(args.input, args.output, args.compressed, args.work_dir);
                        break;
                    default:
                        break;
                }
                if (checksum != 0)
                {
                    LOG_INFO("success. checksum: %u", checksum);
                    success = true;
                }
                else LOG_ERROR("failed to convert file to %s", args.output.c_str());
            }
            break;
            default:
                return 1;
        }
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("%s", e.what());
        success = false;
    }

    log_service->await();
    return success ? 0 : 1;
}
