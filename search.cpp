#include "e7470.h"
#include "search.h"
#include <iostream>
#include <vector>
#include <string>
#include <queue>
#include <algorithm>
#define NOMINMAX
#include <windows.h>
#include "index_format.h"
#include "e7470.h"

extern void init_onnx();
extern void cleanup_onnx();
extern float* embed_text(const std::string& text);

#include <filesystem>

namespace fs = std::filesystem;

struct SearchResult {
    uint32_t dir_index;
    uint32_t file_id;
    uint32_t byte_offset;
    float score;
    char snippet[MAX_SNIPPET_LEN];
    bool operator<(const SearchResult& other) const { return score > other.score; } // Min-heap
};

int search_query(const std::string& query, const std::vector<std::string>& index_dirs) {
    init_onnx();
    float* q_embed = embed_text(query);
    
    e7470_arena_t arena;
    e7470_arena_init(&arena, 1024 * 1024);
    
    float* q_float = e7470_arena_push_floats(&arena, EMBEDDING_DIM);
    memcpy(q_float, q_embed, EMBEDDING_DIM * sizeof(float));
    
    cleanup_onnx();
    
    std::vector<std::string> dirs = index_dirs;
    if (dirs.empty()) {
        dirs.push_back("");
    }
    
    std::priority_queue<SearchResult> pq;
    float* dequant = e7470_arena_push_floats(&arena, EMBEDDING_DIM);
    size_t tile_chunks = E7470_L2_TILE_FLOATS / EMBEDDING_DIM;
    __m256 v_scale = _mm256_set1_ps(1.0f / 127.0f);
    
    struct MappedIndex {
        HANDLE hFile;
        HANDLE hMap;
        void* pView;
    };
    std::vector<MappedIndex> mapped_indices;
    
    for (size_t dir_idx = 0; dir_idx < dirs.size(); ++dir_idx) {
        std::string chunks_path = dirs[dir_idx].empty() ? "index_chunks.bin" : (fs::path(dirs[dir_idx]) / "index_chunks.bin").string();
        
        HANDLE hFile = CreateFileA(chunks_path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == INVALID_HANDLE_VALUE) {
            mapped_indices.push_back({INVALID_HANDLE_VALUE, NULL, NULL});
            continue;
        }
        
        HANDLE hMap = CreateFileMappingA(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
        void* pView = MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
        mapped_indices.push_back({hFile, hMap, pView});
        
        if (!pView) continue;
        
        LARGE_INTEGER li;
        GetFileSizeEx(hFile, &li);
        size_t chunk_count = li.QuadPart / sizeof(ChunkRecord);
        ChunkRecord* chunks = (ChunkRecord*)pView;
        
        for (size_t tile = 0; tile < chunk_count; tile += tile_chunks) {
            size_t end_tile = std::min(tile + tile_chunks, chunk_count);
            
            if (end_tile < chunk_count) {
                E7470_PREFETCH_T1(chunks + end_tile, 0);
            }
            
            for (size_t i = tile; i < end_tile; ++i) {
                const int8_t* src = chunks[i].vector;
                for (int d = 0; d < EMBEDDING_DIM; d += 8) {
                    __m128i v_int8 = _mm_loadl_epi64((const __m128i*)(src + d));
                    __m256i v_int32 = _mm256_cvtepi8_epi32(v_int8);
                    __m256 v_float = _mm256_cvtepi32_ps(v_int32);
                    __m256 v_scaled = _mm256_mul_ps(v_float, v_scale);
                    _mm256_store_ps(dequant + d, v_scaled);
                }
                
                E7470_REDUCE8_DECLARE(dot);
                for (size_t d = 0; d < EMBEDDING_DIM; d += 64) {
                    E7470_REDUCE8_STEP(dot, q_float + d, dequant + d);
                }
                float score = E7470_REDUCE8_FOLD(dot);
                
                if (pq.size() < 10) {
                    SearchResult sr;
                    sr.dir_index = dir_idx;
                    sr.file_id = chunks[i].file_id;
                    sr.byte_offset = chunks[i].byte_offset;
                    sr.score = score;
                    memcpy(sr.snippet, chunks[i].snippet, MAX_SNIPPET_LEN);
                    pq.push(sr);
                } else if (score > pq.top().score) {
                    pq.pop();
                    SearchResult sr;
                    sr.dir_index = dir_idx;
                    sr.file_id = chunks[i].file_id;
                    sr.byte_offset = chunks[i].byte_offset;
                    sr.score = score;
                    memcpy(sr.snippet, chunks[i].snippet, MAX_SNIPPET_LEN);
                    pq.push(sr);
                }
            }
        }
    }
    
    std::vector<SearchResult> results;
    while (!pq.empty()) {
        results.push_back(pq.top());
        pq.pop();
    }
    std::reverse(results.begin(), results.end());
    
    std::cout << "\n--- Search Results ---\n";
    for (const auto& res : results) {
        std::string files_path = dirs[res.dir_index].empty() ? "index_files.bin" : (fs::path(dirs[res.dir_index]) / "index_files.bin").string();
        FILE* f_files = fopen(files_path.c_str(), "rb");
        if (f_files) {
            FileRecord fr;
            fseek(f_files, sizeof(IndexHeader) + res.file_id * sizeof(FileRecord), SEEK_SET);
            fread(&fr, sizeof(FileRecord), 1, f_files);
            std::string snippet_str(res.snippet, MAX_SNIPPET_LEN);
            size_t null_pos = snippet_str.find('\0');
            if (null_pos != std::string::npos) snippet_str = snippet_str.substr(0, null_pos);
            
            std::cout << "[RESULT]|||" << res.score << "|||" << fr.path << "|||" << res.byte_offset << "|||" << snippet_str << "\n";
            fclose(f_files);
        }
    }
    
    for (const auto& mi : mapped_indices) {
        if (mi.pView) UnmapViewOfFile(mi.pView);
        if (mi.hMap) CloseHandle(mi.hMap);
        if (mi.hFile != INVALID_HANDLE_VALUE) CloseHandle(mi.hFile);
    }
    
    e7470_arena_destroy(&arena);
    return 0;
}

