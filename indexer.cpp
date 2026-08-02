#include "e7470.h"
#include "indexer.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <algorithm>
#include <onnxruntime_c_api.h>
#include "index_format.h"

namespace fs = std::filesystem;

static bool has_valid_extension(const fs::path& path) {
    static const std::vector<std::string> valid_exts = {
        ".txt", ".md", ".c", ".h", ".cpp", ".hpp", ".py", ".rs", ".json", ".csv", ".pdf", ".docx"
    };
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return std::find(valid_exts.begin(), valid_exts.end(), ext) != valid_exts.end();
}

static bool should_exclude(const fs::path& path) {
    std::string p = path.string();
    if (p.find("node_modules") != std::string::npos ||
        p.find(".git") != std::string::npos ||
        p.find("build") != std::string::npos) {
        return true;
    }
    return false;
}

#include <unordered_map>
#include <sstream>

std::vector<std::string> chunk_text(const std::string& text, int chunk_size = 350, int overlap = 50) {
    std::vector<std::string> chunks;
    std::vector<std::string> words;
    std::istringstream iss(text);
    std::string word;
    while (iss >> word) words.push_back(word);
    
    if (words.empty()) return chunks;
    
    for (size_t i = 0; i < words.size(); ) {
        int take = std::min<int>(chunk_size, words.size() - i);
        std::string chunk_str;
        for (int j = 0; j < take; ++j) {
            chunk_str += words[i + j] + (j == take - 1 ? "" : " ");
        }
        chunks.push_back(chunk_str);
        if (i + take >= words.size()) break;
        i += (chunk_size - overlap);
    }
    return chunks;
}

std::string extract_text(const fs::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    
    fs::path target_path = path;
    if (ext == ".pdf" || ext == ".docx") {
        target_path = path.string() + ".ext.txt";
    }
    
    std::ifstream t(target_path);
    if (!t.is_open()) return "";
    std::stringstream buffer;
    buffer << t.rdbuf();
    return buffer.str();
}

class BasicTokenizer {
    std::unordered_map<std::string, int> vocab;
    int unk_id = 100, cls_id = 101, sep_id = 102, pad_id = 0;
public:
    BasicTokenizer(const std::string& vocab_path) {
        std::ifstream file(vocab_path);
        std::string line;
        int id = 0;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            vocab[line] = id++;
        }
    }
    
    std::vector<int64_t> encode(const std::string& text, int max_len = 256) {
        std::vector<int64_t> tokens;
        tokens.push_back(cls_id);
        std::string current_word;
        for (char c : text) {
            if (std::isspace(c) || std::ispunct(c)) {
                if (!current_word.empty()) { tokenize_word(current_word, tokens); current_word.clear(); }
                if (std::ispunct(c)) {
                    std::string p(1, (char)std::tolower(c));
                    if (vocab.count(p)) tokens.push_back(vocab[p]);
                    else tokens.push_back(unk_id);
                }
            } else current_word += (char)std::tolower(c);
            if (tokens.size() >= max_len - 1) break;
        }
        if (!current_word.empty() && tokens.size() < max_len - 1) tokenize_word(current_word, tokens);
        tokens.push_back(sep_id);
        while (tokens.size() < max_len) tokens.push_back(pad_id);
        return tokens;
    }
private:
    void tokenize_word(const std::string& word, std::vector<int64_t>& tokens) {
        int start = 0;
        while (start < word.length()) {
            int end = word.length();
            bool found = false;
            while (start < end) {
                std::string sub = word.substr(start, end - start);
                if (start > 0) sub = "##" + sub;
                if (vocab.count(sub)) {
                    tokens.push_back(vocab[sub]);
                    start = end;
                    found = true;
                    break;
                }
                end--;
            }
            if (!found) { tokens.push_back(unk_id); break; }
        }
    }
};

OrtSession* global_session = nullptr;
OrtEnv* global_env = nullptr;
const OrtApi* global_ort = nullptr;
BasicTokenizer* global_tokenizer = nullptr;

e7470_arena_t g_indexer_arena;

void init_onnx() {
    e7470_arena_init(&g_indexer_arena, 1024 * 1024 * 16);
    global_ort = OrtGetApiBase()->GetApi(ORT_API_VERSION);
    global_ort->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "OfflineSearch", &global_env);
    OrtSessionOptions* session_options;
    global_ort->CreateSessionOptions(&session_options);
    global_ort->SetIntraOpNumThreads(session_options, 4);
    std::wstring model_path = L"model/model.onnx";
    if (global_ort->CreateSession(global_env, model_path.c_str(), session_options, &global_session) != nullptr) {
        std::cerr << "Failed to load model. Ensure model/model.onnx exists.\n";
        exit(1);
    }
    global_tokenizer = new BasicTokenizer("model/vocab.txt");
}

void cleanup_onnx() {
    global_ort->ReleaseSession(global_session);
    global_ort->ReleaseEnv(global_env);
    delete global_tokenizer;
    e7470_arena_destroy(&g_indexer_arena);
}

void embed_text_batch(const std::vector<std::string>& batch, std::vector<float*>& out_embeds) {
    e7470_arena_reset(&g_indexer_arena);
    
    int64_t batch_size = batch.size();
    if (batch_size == 0) return;
    int64_t seq_len = 256;
    
    int64_t* input_ids = (int64_t*)e7470_arena_push_aligned(&g_indexer_arena, batch_size * seq_len * sizeof(int64_t), 64);
    int64_t* attention_mask = (int64_t*)e7470_arena_push_aligned(&g_indexer_arena, batch_size * seq_len * sizeof(int64_t), 64);
    int64_t* token_type_ids = (int64_t*)e7470_arena_push_aligned(&g_indexer_arena, batch_size * seq_len * sizeof(int64_t), 64);
    
    for (int64_t b = 0; b < batch_size; ++b) {
        std::vector<int64_t> std_input_ids = global_tokenizer->encode(batch[b], 256);
        for (size_t i = 0; i < seq_len; ++i) {
            int64_t idx = b * seq_len + i;
            input_ids[idx] = std_input_ids[i];
            attention_mask[idx] = (input_ids[idx] != 0) ? 1 : 0;
            token_type_ids[idx] = 0;
        }
    }
    
    OrtMemoryInfo* memory_info;
    global_ort->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory_info);
    
    int64_t input_shape[] = {batch_size, seq_len};
    
    OrtValue* input_tensors[3];
    global_ort->CreateTensorWithDataAsOrtValue(memory_info, (void*)input_ids, batch_size * seq_len * sizeof(int64_t), input_shape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &input_tensors[0]);
    global_ort->CreateTensorWithDataAsOrtValue(memory_info, (void*)attention_mask, batch_size * seq_len * sizeof(int64_t), input_shape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &input_tensors[1]);
    global_ort->CreateTensorWithDataAsOrtValue(memory_info, (void*)token_type_ids, batch_size * seq_len * sizeof(int64_t), input_shape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &input_tensors[2]);
    
    const char* input_names[] = {"input_ids", "attention_mask", "token_type_ids"};
    const char* output_names[] = {"last_hidden_state"};
    
    OrtValue* output_tensor = nullptr;
    global_ort->Run(global_session, nullptr, input_names, (const OrtValue* const*)input_tensors, 3, output_names, 1, &output_tensor);
    
    float* floatarr;
    global_ort->GetTensorMutableData(output_tensor, (void**)&floatarr);
    
    for (int64_t b = 0; b < batch_size; ++b) {
        float* embed = e7470_arena_push_floats(&g_indexer_arena, 384);
        memset(embed, 0, 384 * sizeof(float));
        
        int valid_tokens = 0;
        for (size_t i = 0; i < seq_len; i++) {
            if (attention_mask[b * seq_len + i] == 1) {
                float* src = floatarr + (b * seq_len + i) * 384;
                for (int j = 0; j < 384; j += 8) {
                    __m256 v_src = _mm256_loadu_ps(src + j);
                    __m256 v_dst = _mm256_load_ps(embed + j);
                    v_dst = _mm256_add_ps(v_dst, v_src);
                    _mm256_store_ps(embed + j, v_dst);
                }
                valid_tokens++;
            }
        }
        
        float norm = 0;
        if (valid_tokens > 0) {
            float inv_tokens = 1.0f / valid_tokens;
            __m256 v_inv = _mm256_set1_ps(inv_tokens);
            __m256 v_norm = _mm256_setzero_ps();
            for (int j = 0; j < 384; j += 8) {
                __m256 v_val = _mm256_load_ps(embed + j);
                v_val = _mm256_mul_ps(v_val, v_inv);
                _mm256_store_ps(embed + j, v_val);
                v_norm = _mm256_fmadd_ps(v_val, v_val, v_norm);
            }
            
            __m128 lo = _mm256_castps256_ps128(v_norm);
            __m128 hi = _mm256_extractf128_ps(v_norm, 1);
            __m128 sum = _mm_add_ps(lo, hi);
            sum = _mm_hadd_ps(sum, sum);
            sum = _mm_hadd_ps(sum, sum);
            norm = _mm_cvtss_f32(sum);
        }
        
        norm = std::sqrt(norm);
        if (norm < 1e-6f) norm = 1e-6f;
        float inv_norm = 1.0f / norm;
        __m256 v_inv_norm = _mm256_set1_ps(inv_norm);
        for (int j = 0; j < 384; j += 8) {
            __m256 v_val = _mm256_load_ps(embed + j);
            v_val = _mm256_mul_ps(v_val, v_inv_norm);
            _mm256_store_ps(embed + j, v_val);
        }
        out_embeds.push_back(embed);
    }
    
    global_ort->ReleaseValue(input_tensors[0]);
    global_ort->ReleaseValue(input_tensors[1]);
    global_ort->ReleaseValue(input_tensors[2]);
    global_ort->ReleaseValue(output_tensor);
    global_ort->ReleaseMemoryInfo(memory_info);
}

float* embed_text(const std::string& text) {
    std::vector<std::string> batch = { text };
    std::vector<float*> out_embeds;
    embed_text_batch(batch, out_embeds);
    return out_embeds.empty() ? nullptr : out_embeds[0];
}

struct PendingChunk {
    uint32_t file_id;
    uint32_t byte_offset;
    std::string snippet;
};

int index_folders(const std::string& out_dir, const std::vector<std::string>& folder_paths) {
    init_onnx();
    
    if (!out_dir.empty()) {
        fs::create_directories(out_dir);
    }
    
    std::vector<fs::path> all_files;
    for (const auto& fp : folder_paths) {
        if (!fs::exists(fp)) continue;
        for (auto& entry : fs::recursive_directory_iterator(fp)) {
            if (entry.is_regular_file() && !should_exclude(entry.path()) && has_valid_extension(entry.path())) {
                all_files.push_back(entry.path());
            }
        }
    }
    
    std::ofstream batch_file("batch_extract.txt");
    bool has_batch = false;
    std::unordered_map<std::string, int> pdf_indices;
    int pdf_counter = 0;
    for (const auto& p : all_files) {
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext == ".pdf" || ext == ".docx") {
            batch_file << p.string() << "\n";
            pdf_indices[p.string()] = pdf_counter++;
            has_batch = true;
        }
    }
    batch_file.close();
    
    if (has_batch) {
        std::cout << "Running Python batch extraction for PDF/DOCX...\n";
        std::string cmd = "python extract.py --batch batch_extract.txt \"" + (out_dir.empty() ? "." : out_dir) + "\"";
        system(cmd.c_str());
    }
    
    std::string files_path = out_dir.empty() ? "index_files.bin" : (fs::path(out_dir) / "index_files.bin").string();
    std::string chunks_path = out_dir.empty() ? "index_chunks.bin" : (fs::path(out_dir) / "index_chunks.bin").string();
    
    FILE* f_files = fopen(files_path.c_str(), "wb");
    FILE* f_chunks = fopen(chunks_path.c_str(), "wb");
    if (!f_files || !f_chunks) {
        std::cerr << "Failed to open index files for writing.\n";
        return 1;
    }
    
    IndexHeader header = {0};
    header.magic = INDEX_MAGIC;
    header.version = INDEX_VERSION;
    fwrite(&header, sizeof(header), 1, f_files);
    
    std::vector<std::string> batch_texts;
    std::vector<PendingChunk> batch_info;
    const int BATCH_SIZE = 32;
    
    auto flush_batch = [&]() {
        if (batch_texts.empty()) return;
        std::vector<float*> embeds;
        embed_text_batch(batch_texts, embeds);
        for (size_t b = 0; b < batch_texts.size(); ++b) {
            ChunkRecord cr = {0};
            for (int j = 0; j < 384; j++) {
                float scaled = embeds[b][j] * 127.0f;
                cr.vector[j] = (int8_t)std::max(-128.0f, std::min(127.0f, scaled));
            }
            cr.file_id = batch_info[b].file_id;
            cr.byte_offset = batch_info[b].byte_offset;
            cr.chunk_length = batch_info[b].snippet.size();
            memcpy(cr.snippet, batch_info[b].snippet.c_str(), std::min<size_t>(batch_info[b].snippet.size(), MAX_SNIPPET_LEN - 1));
            fwrite(&cr, sizeof(cr), 1, f_chunks);
            header.chunk_count++;
        }
        batch_texts.clear();
        batch_info.clear();
    };
    
    uint32_t file_id = 0;
    for (const auto& p : all_files) {
        std::cout << "Indexing: " << p.string() << std::endl;
        std::string text;
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        
        if (ext == ".pdf" || ext == ".docx") {
            int idx = pdf_indices[p.string()];
            std::string temp_path = (out_dir.empty() ? "." : out_dir) + "/" + std::to_string(idx) + ".txt";
            std::ifstream t(temp_path);
            if (t.is_open()) {
                std::stringstream buffer;
                buffer << t.rdbuf();
                text = buffer.str();
            }
        } else {
            text = extract_text(p);
        }
        
        if (text.empty()) continue;
        
        FileRecord fr = {0};
        fr.file_id = file_id;
        fr.path_len = std::min<uint32_t>(p.string().size(), MAX_PATH_LEN - 1);
        memcpy(fr.path, p.string().c_str(), fr.path_len);
        fr.mtime = fs::last_write_time(p).time_since_epoch().count();
        fr.file_size = fs::file_size(p);
        fwrite(&fr, sizeof(fr), 1, f_files);
        header.file_count++;
        
        std::vector<std::string> chunks = chunk_text(text);
        uint32_t byte_offset = 0;
        for (const std::string& chunk : chunks) {
            batch_texts.push_back(chunk);
            batch_info.push_back({file_id, byte_offset, chunk});
            if (batch_texts.size() >= BATCH_SIZE) {
                flush_batch();
            }
            byte_offset += chunk.size();
        }
        file_id++;
    }
    flush_batch();
    
    fseek(f_files, 0, SEEK_SET);
    fwrite(&header, sizeof(header), 1, f_files);
    fclose(f_files);
    fclose(f_chunks);
    
    cleanup_onnx();
    std::cout << "Indexed " << header.file_count << " files, " << header.chunk_count << " chunks.\n";
    return 0;
}
