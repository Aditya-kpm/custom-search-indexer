#pragma once
#include <stdint.h>
#include <stddef.h>

#define INDEX_MAGIC 0x4F46464C // "OFFL"
#define INDEX_VERSION 1
#define EMBEDDING_DIM 384
#define MAX_PATH_LEN 512
#define MAX_SNIPPET_LEN 308 // Tuned to pad ChunkRecord to exactly 704 bytes

#pragma pack(push, 1)

struct IndexHeader {
    uint32_t magic;
    uint32_t version;
    uint64_t chunk_count;
    uint64_t file_count;
    char reserved[40]; // Pad header to 64 bytes
};

struct FileRecord {
    uint32_t file_id;
    uint32_t path_len;
    uint64_t mtime;
    uint64_t file_size;
    char path[MAX_PATH_LEN];
};

struct ChunkRecord {
    int8_t vector[EMBEDDING_DIM];
    uint32_t file_id;
    uint32_t byte_offset;
    uint32_t chunk_length;
    char snippet[MAX_SNIPPET_LEN];
};

#pragma pack(pop)

static_assert(sizeof(IndexHeader) == 64, "Header must be 64 bytes");
static_assert(sizeof(ChunkRecord) % 64 == 0, "ChunkRecord must be cache-line aligned");
static_assert(sizeof(ChunkRecord) == 704, "ChunkRecord size must be exactly 704 bytes");
