#include <acul/io/fs/file.hpp>
#include <acul/assert.hpp>
#include <acul/cstring.hpp>
#include <umbf/umbf.hpp>

namespace
{
    constexpr u32 probe_signature = 0x50414d54u;
    const char *expected_source = nullptr;
    u64 expected_size = 0u;
    u32 decode_count = 0u;

    acul::op_result encode_probe(const umbf::segment_buffer &data, u32, int, acul::vector<char> &dst)
    {
        dst = data;
        return acul::make_op_success();
    }

    acul::op_result decode_probe(const char *data, u64 size, u32, acul::vector<char> &dst)
    {
        // Verify that the codec receives the actual mapped address, not a staging copy.
        ACUL_ASSERT(data == expected_source && size == expected_size);
        ++decode_count;
        dst.assign(data, data + static_cast<size_t>(size));
        return acul::make_op_success();
    }

    const umbf::registry::segment_codec probe_codec{encode_probe, decode_probe};

    void verify_checksum(const umbf::read_descriptor &file)
    {
        for (u32 i = 0u; i < file.file->sg_table.size(); ++i)
        {
            acul::vector<char> decoded;
            ACUL_ASSERT(umbf::read_segment(file, i, decoded).success());
        }
        ACUL_ASSERT(umbf::calculate_checksum(file.file->sg_table) == file.file->checksum);
    }
} // namespace

int main(int argc, char **argv)
{
    ACUL_ASSERT(argc == 2);
    umbf::registry::hashmap_resolver resolver;
    umbf::insert_default_segment_codecs(resolver);
    resolver.segment_codecs[probe_signature] = &probe_codec;
    umbf::registry::resolver = &resolver;

    umbf::header header;
    header.type_sign = umbf::sign_block::format::raw;
    const char first[] = "first";
    const char second[] = "second";
    umbf::write_descriptor nested_writer;
    ACUL_ASSERT(umbf::create_write_descriptor(header, nested_writer).success());
    auto *compressed = umbf::add_segment(nested_writer, UMBF_SEGMENT_COMPRESSED);
    umbf::add_raw_block(nested_writer, first, sizeof(first), compressed);
    umbf::add_raw_block(nested_writer, second, sizeof(second), compressed);
    umbf::write_descriptor moved_writer(acul::move(nested_writer));
    ACUL_ASSERT(!nested_writer.fd && moved_writer.active_segment.block_count == 2u);
    ACUL_ASSERT(!moved_writer.active_segment_data.empty());
    nested_writer = acul::move(moved_writer);
    ACUL_ASSERT(!moved_writer.fd && nested_writer.active_segment.block_count == 2u);
    umbf::add_raw_block(nested_writer, nullptr, 0u);

    umbf::write_descriptor writer;
    ACUL_ASSERT(umbf::create_write_descriptor(argv[1], header, writer).success());
    auto *probe = umbf::add_segment(writer, probe_signature);
    umbf::add_raw_block(writer, first, sizeof(first), probe);
    umbf::add_file(writer, nested_writer);
    ACUL_ASSERT(umbf::finalize_file(writer));
    umbf::close_write_descriptor(nested_writer);
    umbf::close_write_descriptor(writer);

    umbf::read_descriptor parent;
    ACUL_ASSERT(umbf::create_read_descriptor(argv[1], parent).success());
    ACUL_ASSERT(parent.mapping && parent.mapping->data());
    const auto &segment = parent.file->sg_table.front();
    expected_source = parent.mapping->data() + parent.payload_offset + segment.offset;
    expected_size = segment.size;
    verify_checksum(parent);
    ACUL_ASSERT(decode_count == 1u);
    auto entry = parent.begin();
    ACUL_ASSERT(decode_count == 2u);
    ACUL_ASSERT(entry->size == sizeof(first) && acul::memcmp(entry->data, first, sizeof(first)) == 0);
    ++entry;
    ACUL_ASSERT(decode_count == 2u);
    ACUL_ASSERT(entry->signature == header.type_sign);
    // A nested file is not a Block instance and therefore has no block tag.
    ACUL_ASSERT(entry->tag == 0u);
    umbf::read_descriptor child;
    ACUL_ASSERT(umbf::create_read_descriptor(parent, entry, child).success());
    ACUL_ASSERT(child.mapping.get() == parent.mapping.get());
    entry = {};
    umbf::close_read_descriptor(parent);

    // Child metadata and bytes remain valid after closing the parent descriptor.
    verify_checksum(child);
    auto block = child.begin();
    ACUL_ASSERT(block->size == sizeof(first) && acul::memcmp(block->data, first, sizeof(first)) == 0);
    ++block;
    ACUL_ASSERT(block->size == sizeof(second) && acul::memcmp(block->data, second, sizeof(second)) == 0);
    ++block;
    ACUL_ASSERT(block->size == 0u);
    ++block;
    ACUL_ASSERT(block == child.end() && !block.failed());
    umbf::close_read_descriptor(child);

    // Reject invalid table locations/descriptors and truncated input without accessing unmapped bytes.
    acul::vector<char> bytes;
    ACUL_ASSERT(acul::fs::read_binary(argv[1], bytes));
    const acul::string bad_path = acul::string(argv[1]) + ".invalid";
    const auto original = bytes;
    constexpr size_t fixed_header_size = sizeof(u32) * 5u;
    constexpr size_t layout_size = sizeof(u64) * 2u;
    acul::bin_stream layout_stream(bytes.data() + fixed_header_size, layout_size);
    u64 table_size = 0u;
    u64 payload_size = 0u;
    layout_stream.read(table_size).read(payload_size);
    const size_t table_offset = fixed_header_size + layout_size + static_cast<size_t>(payload_size);
    ACUL_ASSERT(table_size && table_offset + table_size == bytes.size());
    acul::memset(bytes.data() + fixed_header_size, 0xff, sizeof(u64));
    ACUL_ASSERT(acul::fs::write_binary(bad_path, bytes.data(), bytes.size()));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(!parent.mapping && !parent.file);
    bytes = original;
    acul::memset(bytes.data() + table_offset, 0xff, sizeof(u64));
    ACUL_ASSERT(acul::fs::write_binary(bad_path, bytes.data(), bytes.size()));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(!parent.mapping && !parent.file);
    // Moving the table boundary by one byte leaves an incomplete descriptor.
    bytes = original;
    ACUL_ASSERT(table_size > 0u);
    acul::bin_stream malformed_size;
    malformed_size.write(table_size - 1u);
    acul::memcpy(bytes.data() + fixed_header_size, malformed_size.data(), sizeof(u64));
    ACUL_ASSERT(acul::fs::write_binary(bad_path, bytes.data(), bytes.size()));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(!parent.mapping && !parent.file);
    // Missing layout data and a truncated table must also fail bounded parsing.
    ACUL_ASSERT(acul::fs::write_binary(bad_path, original.data(), fixed_header_size + layout_size - 1u));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(acul::fs::write_binary(bad_path, original.data(), original.size() - 1u));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(acul::fs::write_binary(bad_path, bytes.data(), 3u));
    ACUL_ASSERT(!umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(acul::fs::remove_file(bad_path.c_str()).success());

    // Empty files consist only of the header and layout fields; no table count is stored.
    ACUL_ASSERT(umbf::create_write_descriptor(bad_path, header, writer).success());
    ACUL_ASSERT(umbf::finalize_file(writer));
    umbf::close_write_descriptor(writer);
    ACUL_ASSERT(umbf::create_read_descriptor(bad_path, parent).success());
    ACUL_ASSERT(parent.file->sg_table.empty() && parent.file->checksum == 0u);
    ACUL_ASSERT(parent.begin() == parent.end());
    ACUL_ASSERT(parent.file_size == fixed_header_size + layout_size);
    umbf::close_read_descriptor(parent);
    ACUL_ASSERT(acul::fs::remove_file(bad_path.c_str()).success());
    umbf::registry::resolver = nullptr;
}
