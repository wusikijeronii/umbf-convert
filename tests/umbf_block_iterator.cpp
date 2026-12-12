#include <acul/hash/utils.hpp>
#include <acul/io/fs/cstdio.hpp>
#include <acul/io/fs/file.hpp>
#include <acul/type_traits.hpp>
#include <umbf/umbf.hpp>

static_assert(!acul::is_copy_constructible_v<umbf::write_descriptor>);
static_assert(acul::is_nothrow_move_constructible_v<umbf::write_descriptor>);
static_assert(!acul::is_constructible_v<umbf::block_iterator, const umbf::write_descriptor &>);
static_assert(acul::is_constructible_v<umbf::block_iterator, const umbf::read_descriptor &>);
static_assert(!acul::is_polymorphic_v<umbf::file_descriptor_base>);

namespace
{
    constexpr u32 value_signature = 0x31545354u;

    struct value_block final : umbf::block
    {
        u32 value = 0u;

        u32 signature() const noexcept override { return value_signature; }
    };

    umbf::block *read_value(acul::bin_stream &stream)
    {
        auto *value = acul::alloc<value_block>();
        stream.read(value->value);
        return value;
    }

    void write_value(acul::bin_stream &stream, umbf::block *value)
    {
        stream.write(static_cast<value_block *>(value)->value);
    }

    const umbf::registry::block_stream value_stream{read_value, write_value};
} // namespace

int main(int argc, char **argv)
{
    ACUL_ASSERT(argc == 2);

    umbf::registry::hashmap_resolver resolver;
    umbf::insert_default_block_streams(resolver);
    resolver.block_streams[value_signature] = &value_stream;
    umbf::registry::resolver = &resolver;

    umbf::write_descriptor builder;
    umbf::header header;
    header.vendor_sign = UMBF_VENDOR_ID;
    header.type_sign = umbf::sign_block::format::raw;
    ACUL_ASSERT(umbf::create_write_descriptor(argv[1], header, builder).success());
    ACUL_ASSERT(acul::fflush(builder.fd) == 0);
    acul::vector<char> initial_header;
    ACUL_ASSERT(acul::fs::read_binary(argv[1], initial_header));
    constexpr size_t top_level_header_size = sizeof(u32) * 5u + sizeof(u64) * 2u;
    ACUL_ASSERT(initial_header.size() == top_level_header_size);

    value_block values[3];
    values[0].value = 11u;
    values[1].value = 22u;
    values[2].value = 33u;
    umbf::add_block(builder, &values[0]);
    auto *group = umbf::add_segment(builder);
    umbf::add_block(builder, &values[1], group);
    umbf::add_block(builder, &values[2], group);
    FILE *original_fd = builder.fd;
    umbf::write_descriptor moved(acul::move(builder));
    ACUL_ASSERT(!builder.fd && !builder.file && moved.fd == original_fd);
    // move assignment must close its old resource before taking over the active writer.
    ACUL_ASSERT(umbf::create_write_descriptor(header, builder).success());
    builder = acul::move(moved);
    ACUL_ASSERT(!moved.fd && !moved.file && builder.fd == original_fd);
    ACUL_ASSERT(umbf::finalize_file(builder));
    const auto final_position = acul::ftell(builder.fd);
    ACUL_ASSERT(umbf::finalize_file(builder));
    ACUL_ASSERT(acul::ftell(builder.fd) == final_position);
    const auto checksum = builder.file->checksum;
    umbf::close_write_descriptor(builder);

    umbf::read_descriptor descriptor;
    ACUL_ASSERT(umbf::create_read_descriptor(argv[1], descriptor).success());
    ACUL_ASSERT(descriptor.file->sg_table.size() == 2u);
    ACUL_ASSERT(descriptor.file->sg_table[0].block_count == 1u);
    ACUL_ASSERT(descriptor.file->sg_table[1].block_count == 2u);
    ACUL_ASSERT(descriptor.file->sg_table[0].offset == 0u);
    ACUL_ASSERT(descriptor.file->sg_table[1].offset == descriptor.file->sg_table[0].size);

    FILE *source = acul::fopen(argv[1], "rb");
    ACUL_ASSERT(source);
    ACUL_ASSERT(acul::fseek(source, 0, SEEK_END) == 0);
    const auto source_size = acul::ftell(source);
    ACUL_ASSERT(source_size > 0);
    constexpr size_t segment_descriptor_size = sizeof(u64) * 2u + sizeof(u32) * 3u;
    const size_t table_size = descriptor.file->sg_table.size() * segment_descriptor_size;
    const size_t payload_size = static_cast<size_t>(source_size) - top_level_header_size - table_size;
    acul::vector<char> final_header(top_level_header_size);
    ACUL_ASSERT(acul::fseek(source, 0, SEEK_SET) == 0);
    ACUL_ASSERT(acul::fread(final_header.data(), 1u, final_header.size(), source) == final_header.size());
    acul::bin_stream header_stream(final_header.data() + sizeof(u32) * 5u, sizeof(u64) * 2u);
    u64 stored_table_size = 0u;
    u64 stored_payload_size = 0u;
    header_stream.read(stored_table_size).read(stored_payload_size);
    ACUL_ASSERT(stored_table_size == table_size && stored_payload_size == payload_size);
    acul::fclose(source);
    ACUL_ASSERT(umbf::calculate_checksum(descriptor.file->sg_table) == checksum);
    ACUL_ASSERT(descriptor.file->checksum == checksum);

    umbf::block_iterator block(descriptor);
    auto first = block++;
    ACUL_ASSERT(first != umbf::block_iterator{});
    ACUL_ASSERT(first->signature == value_signature);
    auto first_base = first.read();
    ACUL_ASSERT(first_base && first_base->signature() == value_signature);
    auto *first_value = static_cast<value_block *>(first_base.get());
    ACUL_ASSERT(first_value->value == values[0].value);

    for (size_t index = 1u; index < 3u; ++index)
    {
        ACUL_ASSERT(block != umbf::block_iterator{});
        ACUL_ASSERT(block->signature == value_signature);
        auto value_base = umbf::get_block(block);
        ACUL_ASSERT(value_base && value_base->signature() == value_signature);
        auto *value = static_cast<value_block *>(value_base.get());
        ACUL_ASSERT(value->value == values[index].value);
        ++block;
    }
    ACUL_ASSERT(block == umbf::block_iterator{});

    umbf::close_read_descriptor(descriptor);
    return 0;
}
