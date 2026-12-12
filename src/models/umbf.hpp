#pragma once

#include <umbf/umbf.hpp>
#include <umbf/ext/image/image.hpp>
#include <umbf/ext/material/material.hpp>
#include <umbf/ext/scene/scene.hpp>
#include "jsonbase.hpp"

namespace models
{
    class umbf_root : public json_base
    {
    public:
        u32 type_sign = umbf::sign_block::format::none;

        umbf_root() : umbf_root(umbf::sign_block::format::none) {}
        virtual bool deserialize_object(const rapidjson::Value &obj) override;

    protected:
        umbf_root(u32 type) : type_sign(type) {}
    };

    class i_path final : public umbf_root
    {
    public:
        i_path(u32 type_id) : umbf_root(type_id) {}
        virtual bool deserialize_object(const rapidjson::Value &obj) override;

        void path(const acul::string &path) { _path = path; }
        acul::string path() const { return _path; }

    private:
        acul::string _path;
    };

    class image final : public umbf_root
    {
    public:
        explicit image(const acul::shared_ptr<umbf_root> &serializer = nullptr, u32 signature = 0)
            : umbf_root(umbf::sign_block::format::image), _signature(signature), _serializer(serializer)
        {
        }

        virtual bool deserialize_object(const rapidjson::Value &obj) override;

        acul::shared_ptr<umbf_root> serializer() const { return _serializer; }

        u32 signature() const { return _signature; }

    private:
        u32 _signature;
        acul::shared_ptr<umbf_root> _serializer;
    };

    class atlas final : public umbf_root
    {
    public:
        explicit atlas() : umbf_root(umbf::sign_block::format::image) {}

        virtual bool deserialize_object(const rapidjson::Value &obj) override;

        const acul::vector<acul::shared_ptr<i_path>> &images() const { return _images; }

        u8 type() const { return _type; }

        u8 bytes_per_channel() const { return _bytes_per_channel; }

    private:
        u8 _bytes_per_channel;
        u8 _type;
        acul::vector<acul::shared_ptr<i_path>> _images;
    };

    class material final : public umbf_root
    {
    public:
        explicit material() : umbf_root(umbf::sign_block::format::material) {}
        const acul::vector<acul::shared_ptr<umbf_root>> &textures() const { return _textures; }

        umbf::material_node albedo() const { return _albedo_node; }

        virtual bool deserialize_object(const rapidjson::Value &obj) override;

    private:
        acul::vector<acul::shared_ptr<umbf_root>> _textures;
        umbf::material_node _albedo_node;

        static void parse_node_info(const rapidjson::Value &nodeInfo, umbf::material_node &node);
    };

    class mesh final : public json_base
    {
    public:
        virtual bool deserialize_object(const rapidjson::Value &obj) override;

        acul::string path() const { return _path; }
        void path(acul::string &path) { _path = path; }

        int mat_id() const { return _mat_id; }
        void mat_id(int mat_id) { _mat_id = mat_id; }

    private:
        acul::string _path;
        int _mat_id = -1;
    };

    class scene final : public umbf_root
    {
    public:
        struct material_node
        {
            acul::string name;
            acul::shared_ptr<umbf_root> asset;
        };

        explicit scene() : umbf_root(umbf::sign_block::format::scene) {}

        acul::vector<acul::shared_ptr<mesh>> &meshes() { return _meshes; }

        const acul::vector<acul::shared_ptr<umbf_root>> &textures() const { return _textures; }

        const acul::vector<material_node> &materials() const { return _materials; }

        virtual bool deserialize_object(const rapidjson::Value &obj) override;

    private:
        acul::vector<acul::shared_ptr<mesh>> _meshes;
        acul::vector<acul::shared_ptr<umbf_root>> _textures;
        acul::vector<material_node> _materials;

        bool deserialize_meshes(const rapidjson::Value &obj);
        bool deserialize_textures(const rapidjson::Value &obj);
        bool deserialize_materials(const rapidjson::Value &obj);
    };

    class target final : public umbf_root
    {
    public:
        target() : umbf_root(umbf::sign_block::format::target) {}

        virtual bool deserialize_object(const rapidjson::Value &obj) override;

        acul::string url() const { return _url; }

        const umbf::header &header() const { return _header; }

        u32 tag() const { return _tag; }

        u32 checksum() const { return _checksum; }

    private:
        umbf::header _header;
        u32 _tag = 0u;
        acul::string _url;
        u32 _checksum;
    };

    struct file_node
    {
        acul::string name;                // name of the file node.
        acul::vector<file_node> children;  // child nodes of this file node.
        bool is_folder{false};            // flag indicating if the node is a folder.
        acul::shared_ptr<umbf_root> asset; // shared pointer to the asset associated with the node.
    };

    class library final : public umbf_root
    {
    public:
        explicit library() : umbf_root(umbf::sign_block::format::library) {}

        virtual bool deserialize_object(const rapidjson::Value &obj) override
        { return parse_file_tree(obj, _file_tree); }

        const file_node &file_tree() const { return _file_tree; }

    private:
        file_node _file_tree;

        static bool parse_file_tree(const rapidjson::Value &obj, file_node &node);

        static acul::shared_ptr<umbf_root> parse_asset(const rapidjson::Value &obj, file_node &node);
    };
} // namespace models
