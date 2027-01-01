#ifndef LINGOHIMAL_MODELS_MODEL_MANAGER_HPP
#define LINGOHIMAL_MODELS_MODEL_MANAGER_HPP

#include "lingohimal/common/types.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace lingohimal::models {

struct ModelFileEntry {
    std::string relative_path;
    std::uint64_t expected_size = 0;
    std::string checksum;
};

struct ModelManifest {
    std::string id;
    std::string name;
    std::string version;
    std::string backend;
    std::string source_lang;
    std::string target_lang;
    std::vector<ModelFileEntry> files;
    std::filesystem::path directory;
};

class ModelManager {
public:
    explicit ModelManager(std::filesystem::path root_directory);

    const std::filesystem::path& RootDirectory() const noexcept {
        return root_directory_;
    }

    /* Scans the models directory for subdirectories containing manifest.json. */
    Result<std::vector<ModelManifest>> ListModels() const;

    /* Validates and copies a local model directory into the managed models root. */
    Result<ModelManifest> ImportModel(const std::filesystem::path& source_dir);

    /* Verifies existence, path safety, and byte sizes for every file in the manifest. */
    Error VerifyModel(const ModelManifest& manifest) const;

    /* Parses a manifest.json file from disk. */
    static Result<ModelManifest> LoadManifest(const std::filesystem::path& manifest_path);

    /* Returns true if relative_path stays within base_dir without traversal. */
    static bool IsSafeRelativePath(const std::filesystem::path& relative_path);

private:
    std::filesystem::path root_directory_;
};

} /* namespace lingohimal::models */

#endif /* LINGOHIMAL_MODELS_MODEL_MANAGER_HPP */
