#include <acul/assert.hpp>
#include <acul/cstring.hpp>
#include <umbf/ext/image/image.hpp>

namespace
{
    void check_target(const acul::unique_ptr<umbf::block> &block, const umbf::target &expected)
    {
        ACUL_ASSERT(block && block->signature() == umbf::sign_block::target);
        const auto *target = static_cast<const umbf::target *>(block.get());
        ACUL_ASSERT(target->url == expected.url && target->tag == expected.tag);
        ACUL_ASSERT(target->header.vendor_sign == expected.header.vendor_sign);
        ACUL_ASSERT(target->header.vendor_version == expected.header.vendor_version);
        ACUL_ASSERT(target->header.spec_version == expected.header.spec_version);
        ACUL_ASSERT(target->header.type_sign == expected.header.type_sign);
        ACUL_ASSERT(target->checksum == expected.checksum);
    }
} // namespace

int main(int argc, char **argv)
{
    ACUL_ASSERT(argc == 2);
    umbf::registry::hashmap_resolver resolver;
    umbf::insert_default_block_streams(resolver);
    umbf::insert_default_segment_codecs(resolver);
    umbf::insert_image_streams(resolver);
    umbf::insert_image_codecs(resolver);
    umbf::registry::resolver = &resolver;

    umbf::target origin;
    constexpr u32 origin_tag = 0xabcdef01u;
    origin.tag = origin_tag;
    origin.url = "assets://scene_presets/car/decal.umia";
    origin.header.vendor_sign = UMBF_VENDOR_ID;
    origin.header.vendor_version = 17u;
    origin.header.spec_version = 3u;
    origin.header.type_sign = umbf::sign_block::format::image;
    origin.checksum = 0x87654321u;
    umbf::target cached = origin;
    constexpr u32 cached_tag = 0x12345678u;
    cached.tag = cached_tag;
    cached.url = "data/cache/images/decal.umia";
    constexpr u32 custom_tag = 0xf1234567u;
    constexpr u32 unknown_signature = 0x11223344u;
    unsigned char pixels[3u * 4u * 4u];
    for (size_t i = 0; i < sizeof(pixels); ++i) pixels[i] = static_cast<unsigned char>(i * 17u);
    umbf::image2d image;
    image.width = 3u;
    image.height = 4u;
    image.channels = {"R", "G", "B", "A"};
    image.format = {umbf::image_type::uint, 1u};
    image.pixels = pixels;
    image.tag = custom_tag;

    for (const u32 codec : {UMBF_SEGMENT_RAW, UMBF_SEGMENT_COMPRESSED, UMBF_SEGMENT_COMPRESSED_IMAGE})
    {
        umbf::write_descriptor writer;
        umbf::header header;
        header.type_sign = umbf::sign_block::format::image;
        ACUL_ASSERT(umbf::create_write_descriptor(argv[1], header, writer).success());
        auto *segment = umbf::add_segment(writer, codec);
        umbf::add_block(writer, &cached, segment);
        umbf::add_block(writer, &image, segment);
        umbf::add_raw_block(writer, pixels, sizeof(pixels), segment, custom_tag);
        umbf::add_block(writer, &origin, segment);
        umbf::target untagged = origin;
        untagged.tag = 0u;
        umbf::add_block(writer, &untagged, segment);
        ACUL_ASSERT(umbf::finalize_file(writer));
        umbf::close_write_descriptor(writer);

        umbf::read_descriptor reader;
        ACUL_ASSERT(umbf::create_read_descriptor(argv[1], reader).success());
        auto it = reader.begin();
        ACUL_ASSERT(it != reader.end());
        ACUL_ASSERT(it->tag == cached_tag);
        check_target(umbf::get_block(it), cached);
        ++it;
        ACUL_ASSERT(it != reader.end() && it->signature == image.signature() && it->tag == custom_tag);
        auto restored_block = umbf::get_block(it);
        ACUL_ASSERT(restored_block && restored_block->signature() == image.signature());
        auto *restored = static_cast<umbf::image2d *>(restored_block.get());
        ACUL_ASSERT(restored->tag == custom_tag);
        ACUL_ASSERT(restored->size() == sizeof(pixels));
        ACUL_ASSERT(acul::memcmp(restored->pixels, pixels, sizeof(pixels)) == 0);
        acul::release(static_cast<char *>(restored->pixels));
        restored->pixels = nullptr;
        ++it;
        ACUL_ASSERT(it != reader.end() && it->signature == umbf::sign_block::raw && it->tag == custom_tag);
        ACUL_ASSERT(it->size == sizeof(pixels) && acul::memcmp(it->data, pixels, sizeof(pixels)) == 0);
        ACUL_ASSERT(!umbf::get_block(it)); // Unknown types must not shift or hide subsequent blocks.
        ++it;
        ACUL_ASSERT(it != reader.end());
        ACUL_ASSERT(it->tag == origin_tag);
        check_target(umbf::get_block(it), origin);
        ++it;
        ACUL_ASSERT(it != reader.end() && it->tag == 0u);
        check_target(umbf::get_block(it), untagged);
        ++it;
        ACUL_ASSERT(it == reader.end() && !it.failed());
    }

    // Optional block streams preserve tags and skip unknown blocks without losing alignment.
    acul::bin_stream stream;
    ACUL_ASSERT(umbf::write_block_to_stream(stream, cached));
    stream.write(u64{9u}).write(unknown_signature).write(custom_tag).write(u8{42u});
    stream.write(u64{0u});
    origin.tag = custom_tag;
    ACUL_ASSERT(umbf::write_block_to_stream(stream, origin));
    umbf::target untagged = origin;
    untagged.tag = 0u;
    ACUL_ASSERT(umbf::write_block_to_stream(stream, untagged));
    stream.pos(0u);
    acul::unique_ptr<umbf::block> restored;
    ACUL_ASSERT(umbf::read_block_from_stream(stream, restored));
    check_target(restored, cached);
    // Unknown and empty records produce no Block, so there is no tag to inspect.
    ACUL_ASSERT(umbf::read_block_from_stream(stream, restored) && !restored);
    ACUL_ASSERT(umbf::read_block_from_stream(stream, restored) && !restored);
    ACUL_ASSERT(umbf::read_block_from_stream(stream, restored));
    check_target(restored, origin);
    ACUL_ASSERT(umbf::read_block_from_stream(stream, restored));
    check_target(restored, untagged);
    ACUL_ASSERT(stream.pos() == stream.size());
    umbf::registry::resolver = nullptr;
}
