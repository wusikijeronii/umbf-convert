#include "models/umbf.hpp"

int main(int argc, char **argv)
{
    ACUL_ASSERT(argc == 2);
    models::image image;
    ACUL_ASSERT(image.deserialize_from_file(argv[1]));
    const auto source = acul::static_pointer_cast<models::i_path>(image.serializer());
    ACUL_ASSERT(source->path() == "test_image.png");

    models::mesh mesh;
    rapidjson::Document document;
    document.Parse(R"({"path":"../meshes/cube.obj"})");
    ACUL_ASSERT(mesh.deserialize_object(document));
    ACUL_ASSERT(mesh.path() == "../meshes/cube.obj");

    for (const char *url : {"../textures/image.umia", "assets://textures/image.umia"})
    {
        document.Parse(R"({"url":"", "target_type":"image"})");
        document["url"].SetString(url, document.GetAllocator());
        models::target target;
        ACUL_ASSERT(target.deserialize_object(document));
        ACUL_ASSERT(target.url() == url);
    }
}
