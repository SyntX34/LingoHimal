#include "lingohimal/models/model_manager.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace lingohimal::models {

namespace {

/* Minimal JSON string field extractor for trusted-shape manifest.json files. */
std::string ExtractJsonString(const std::string& content, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    std::size_t pos = content.find(pattern);
    if (pos == std::string::npos) {
        return {};
    }
    pos = content.find(':', pos + pattern.size());
    if (pos == std::string::npos) {
        return {};
    }
    pos = content.find('"', pos + 1);
    if (pos == std::string::npos) {
        return {};
    }
    const std::size_t start = pos + 1;
    std::string out;
    bool escaped = false;
    for (std::size_t i = start; i < content.size(); ++i) {
        const char ch = content[i];
        if (escaped) {
            out.push_back(ch);
            escaped = false;
        } else if (ch == '\\') {
            escaped = true;
        } else if (ch == '"') {
            return out;
        } else {
            out.push_back(ch);
        }
    }
    return {};
}

bool ContainsInvalidIdChars(const std::string& id) {
    if (id.empty()) {
        return true;
    }
    for (char ch : id) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.';
        if (!ok) {
            return true;
        }
    }
    return id.find("..") != std::string::npos;
}

} /* namespace */

ModelManager::ModelManager(std::filesystem::path root_directory)
    : root_directory_(std::move(root_directory)) {}

bool ModelManager::IsSafeRelativePath(const std::filesystem::path& relative_path) {
    if (relative_path.empty() || relative_path.is_absolute()) {
        return false;
    }
    for (const auto& part : relative_path) {
        if (part == "..") {
            return false;
        }
    }
    return true;
}

Result<ModelManifest> ModelManager::LoadManifest(const std::filesystem::path& manifest_path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(manifest_path, ec)) {
        return Result<ModelManifest>::Failure(ErrorCode::ModelNotFound,
                                              "Manifest file not found: " + manifest_path.string());
    }

    const auto file_size = std::filesystem::file_size(manifest_path, ec);
    if (ec || file_size > 1024U * 1024U) {
        return Result<ModelManifest>::Failure(ErrorCode::LimitExceeded,
                                              "Manifest file is unreadable or exceeds 1 MB limit.");
    }

    std::ifstream in(manifest_path, std::ios::binary);
    if (!in) {
        return Result<ModelManifest>::Failure(ErrorCode::IoError,
                                              "Failed to open manifest: " + manifest_path.string());
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string content = buffer.str();

    ModelManifest manifest;
    manifest.id = ExtractJsonString(content, "id");
    manifest.name = ExtractJsonString(content, "name");
    manifest.version = ExtractJsonString(content, "version");
    manifest.backend = ExtractJsonString(content, "backend");
    manifest.source_lang = ExtractJsonString(content, "source_lang");
    manifest.target_lang = ExtractJsonString(content, "target_lang");
    manifest.directory = manifest_path.parent_path();

    if (ContainsInvalidIdChars(manifest.id) || manifest.backend.empty() ||
        manifest.source_lang.empty() || manifest.target_lang.empty()) {
        return Result<ModelManifest>::Failure(
            ErrorCode::ModelInvalid,
            "Manifest is missing required fields (id, backend, source_lang, target_lang) or contains invalid characters.");
    }

    if (manifest.name.empty()) {
        manifest.name = manifest.id;
    }
    if (manifest.version.empty()) {
        manifest.version = "0.0.0";
    }

    return Result<ModelManifest>::Success(std::move(manifest));
}

Result<std::vector<ModelManifest>> ModelManager::ListModels() const {
    std::vector<ModelManifest> results;
    std::error_code ec;
    if (!std::filesystem::exists(root_directory_, ec)) {
        return Result<std::vector<ModelManifest>>::Success(std::move(results));
    }

    for (const auto& entry : std::filesystem::directory_iterator(root_directory_, ec)) {
        if (ec) {
            return Result<std::vector<ModelManifest>>::Failure(ErrorCode::IoError,
                                                               "Failed to scan models directory.");
        }
        if (!entry.is_directory()) {
            continue;
        }
        const auto manifest_path = entry.path() / "manifest.json";
        if (!std::filesystem::is_regular_file(manifest_path, ec)) {
            continue;
        }
        auto loaded = LoadManifest(manifest_path);
        if (loaded.Ok()) {
            results.push_back(std::move(loaded.value));
        }
    }

    std::sort(results.begin(), results.end(),
              [](const ModelManifest& a, const ModelManifest& b) { return a.id < b.id; });
    return Result<std::vector<ModelManifest>>::Success(std::move(results));
}

Result<ModelManifest> ModelManager::ImportModel(const std::filesystem::path& source_dir) {
    std::error_code ec;
    if (!std::filesystem::is_directory(source_dir, ec)) {
        return Result<ModelManifest>::Failure(ErrorCode::ModelNotFound,
                                              "Source model directory does not exist.");
    }

    auto manifest_result = LoadManifest(source_dir / "manifest.json");
    if (!manifest_result.Ok()) {
        return manifest_result;
    }

    const auto& manifest = manifest_result.value;
    std::filesystem::create_directories(root_directory_, ec);
    if (ec) {
        return Result<ModelManifest>::Failure(ErrorCode::IoError,
                                              "Failed to create models root directory.");
    }

    const auto dest_dir = root_directory_ / manifest.id;
    std::filesystem::create_directories(dest_dir, ec);
    if (ec) {
        return Result<ModelManifest>::Failure(ErrorCode::IoError,
                                              "Failed to create destination model directory.");
    }

    for (const auto& entry : std::filesystem::recursive_directory_iterator(source_dir, ec)) {
        if (ec) {
            return Result<ModelManifest>::Failure(ErrorCode::IoError,
                                                  "Failed to read source model directory.");
        }
        const auto rel = std::filesystem::relative(entry.path(), source_dir, ec);
        if (ec || !IsSafeRelativePath(rel)) {
            return Result<ModelManifest>::Failure(ErrorCode::PathTraversal,
                                                  "Rejected unsafe path inside model directory.");
        }
        const auto target = dest_dir / rel;
        if (entry.is_directory()) {
            std::filesystem::create_directories(target, ec);
        } else if (entry.is_regular_file()) {
            std::filesystem::create_directories(target.parent_path(), ec);
            std::filesystem::copy_file(entry.path(), target,
                                       std::filesystem::copy_options::overwrite_existing, ec);
        }
        if (ec) {
            return Result<ModelManifest>::Failure(ErrorCode::IoError,
                                                  "Failed to copy model file: " + rel.string());
        }
    }

    auto imported = LoadManifest(dest_dir / "manifest.json");
    return imported;
}

Error ModelManager::VerifyModel(const ModelManifest& manifest) const {
    if (manifest.directory.empty()) {
        return Error::Make(ErrorCode::ModelInvalid, "Model directory path is empty.");
    }
    std::error_code ec;
    if (!std::filesystem::is_directory(manifest.directory, ec)) {
        return Error::Make(ErrorCode::ModelNotFound, "Model directory does not exist.");
    }
    if (!std::filesystem::is_regular_file(manifest.directory / "manifest.json", ec)) {
        return Error::Make(ErrorCode::ModelNotFound, "manifest.json is missing.");
    }

    for (const auto& file : manifest.files) {
        const std::filesystem::path rel(file.relative_path);
        if (!IsSafeRelativePath(rel)) {
            return Error::Make(ErrorCode::PathTraversal,
                               "Unsafe file path in manifest: " + file.relative_path);
        }
        const auto full = manifest.directory / rel;
        if (!std::filesystem::is_regular_file(full, ec)) {
            return Error::Make(ErrorCode::IntegrityCheckFailed,
                               "Missing model file: " + file.relative_path);
        }
        if (file.expected_size > 0) {
            const auto actual_size = std::filesystem::file_size(full, ec);
            if (ec || actual_size != file.expected_size) {
                return Error::Make(ErrorCode::IntegrityCheckFailed,
                                   "File size mismatch for: " + file.relative_path);
            }
        }
    }

    return Error::Success();
}

} /* namespace lingohimal::models */
