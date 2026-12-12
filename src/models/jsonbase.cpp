#ifdef GetObject
    #undef GetObject
    #undef GetObjectA
#endif

#include "jsonbase.hpp"
#include <acul/io/fs/file.hpp>
#include <acul/map.hpp>
#include <rapidjson/error/en.h>
#include <umbf/ext/image/image.hpp>
#include <umbf/ext/material/material.hpp>
#include <umbf/ext/scene/scene.hpp>
#include <umbf/umbf.hpp>

namespace models
{
    bool json_base::deserialize_from_file(const acul::string &path, rapidjson::Document &object)
    {
        _error.clear();
        acul::string contents;
        if (!acul::fs::read_text(path, contents))
        {
            _error = "failed to read json file: " + path;
            return false;
        }
        if (!init_document(contents, object))
        {
            _error = acul::format("failed to parse json file '%s' at offset %zu: %s", path.c_str(),
                                  object.GetErrorOffset(), rapidjson::GetParseError_En(object.GetParseError()));
            return false;
        }
        if (deserialize_object(object)) return true;
        _error = "failed to deserialize json file: " + path;
        return false;
    }

    bool json_base::deserialize_from_file(const acul::string &path)
    {
        rapidjson::Document object;
        return deserialize_from_file(path, object);
    }

    bool json_base::init_document(const acul::string &s, rapidjson::Document &doc)
    {
        if (s.empty()) return false;
        return !doc.Parse(s.c_str()).HasParseError() ? true : false;
    }

    template <> bool get_field<bool>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsBool()) throw acul::runtime_error("field " + acul::string(key) + " is not a bool");
            return val.GetBool();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return false;
    }

    template <> int get_field<int>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsInt()) throw acul::runtime_error("field " + acul::string(key) + " is not an int");
            return val.GetInt();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }

    template <> i64 get_field<i64>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsInt64()) throw acul::runtime_error("field " + acul::string(key) + " is not an i64");
            return val.GetInt64();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }

    template <> u64 get_field<u64>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsUint64()) throw acul::runtime_error("field " + acul::string(key) + " is not an u64");
            return val.GetUint64();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }

    template <> f32 get_field<f32>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsFloat()) throw acul::runtime_error("field " + acul::string(key) + " is not a float");
            return val.GetFloat();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }

    template <> f64 get_field<f64>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsDouble()) throw acul::runtime_error("field " + acul::string(key) + " is not a double");
            return val.GetDouble();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }

    template <> acul::string get_field<acul::string>(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsString()) throw acul::runtime_error("field " + acul::string(key) + " is not a string");
            return val.GetString();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return "";
    }

    template <>
    rapidjson::Value::ConstObject get_field<rapidjson::Value::ConstObject>(const rapidjson::Value &obj, const char *key,
                                                                           bool required)
    {
        static const rapidjson::Value empty_object(rapidjson::kObjectType);

        if (obj.HasMember(key))
        {
            const rapidjson::Value &val = obj[key];
            if (!val.IsObject()) throw acul::runtime_error("field " + acul::string(key) + " is not an object");
            return val.GetObject();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return empty_object.GetObject();
    }

    template <>
    rapidjson::Value::ConstArray get_field<rapidjson::Value::ConstArray>(const rapidjson::Value &obj, const char *key,
                                                                         bool required)
    {
        static const rapidjson::Value emptyArray(rapidjson::kArrayType);
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsArray()) throw acul::runtime_error("field " + acul::string(key) + " is not an array");
            return val.GetArray();
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return emptyArray.GetArray();
    }

    template <>
    umbf::image_type get_field<umbf::image_type>(const rapidjson::Value &obj, const char *key, bool required)
    {
        acul::string str = get_field<acul::string>(obj, key, required);
        if (str == "uint") return umbf::image_type::uint;
        else if (str == "sfloat") return umbf::image_type::sfloat;
        if (required) throw acul::runtime_error(acul::format("format value '%s' is invalid", str.c_str()));
        return umbf::image_type::none;
    }

    template <> amal::vec3 get_field<amal::vec3>(const rapidjson::Value &obj, const char *key, bool required)
    {
        auto vec3 = get_field<rapidjson::Value::ConstArray>(obj, key, required);
        return amal::vec3(vec3[0].GetFloat(), vec3[1].GetFloat(), vec3[2].GetFloat());
    }

    u32 get_format_field(const rapidjson::Value &obj, const char *key)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsString()) throw acul::runtime_error("field " + acul::string(key) + " is not a string");
            acul::string str = val.GetString();
            if (str == "material") return umbf::sign_block::format::material;
            if (str == "image") return umbf::sign_block::format::image;
            if (str == "scene") return umbf::sign_block::format::scene;
            if (str == "target") return umbf::sign_block::format::target;
            if (str == "library") return umbf::sign_block::format::library;
            if (str == "raw") return umbf::sign_block::format::raw;
            throw acul::runtime_error("field " + acul::string(key) + " is not a valid asset type");
        }
        throw acul::runtime_error("missing field " + acul::string(key));
        return umbf::sign_block::format::none;
    }

    u32 get_image_type(const rapidjson::Value &obj, const char *key, bool required)
    {
        if (obj.HasMember(key))
        {
            auto &val = obj[key];
            if (!val.IsString()) throw acul::runtime_error("field " + acul::string(key) + " is not a string");
            if (val == "2D") return umbf::sign_block::image;
            if (val == "atlas") return umbf::sign_block::atlas;
            throw acul::runtime_error("field " + acul::string(key) + " is not a valid texture type");
        }
        if (required) throw acul::runtime_error("missing field " + acul::string(key));
        return 0;
    }
} // namespace models
