#include "lingohimal/audio/audio_devices.hpp"
#include "lingohimal/common/hardware.hpp"
#include "lingohimal/core/translation_engine.hpp"
#include "lingohimal/language/language_detector.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

#ifndef LINGOHIMAL_VERSION
#define LINGOHIMAL_VERSION "0.1.0"
#endif

void PrintHelp() {
    std::cout
        << "LingoHimal " << LINGOHIMAL_VERSION << " (Offline Language Translator)\n\n"
        << "Usage:\n"
        << "  lingohimal translate [--from LANG] [--to LANG] [--auto] [--text TEXT]\n"
        << "  lingohimal detect --text TEXT\n"
        << "  lingohimal models list [--dir PATH]\n"
        << "  lingohimal models import PATH [--dir DEST]\n"
        << "  lingohimal models verify [--dir PATH]\n"
        << "  lingohimal devices list\n"
        << "  lingohimal --help\n"
        << "  lingohimal --version\n\n"
        << "When --text is omitted in translate or detect, input is read from stdin.\n";
}

std::string ReadStdin() {
    std::ostringstream buffer;
    buffer << std::cin.rdbuf();
    return buffer.str();
}

int HandleTranslate(const std::vector<std::string>& args) {
    lingohimal::EngineConfig config;
    lingohimal::translation::TranslationRequest request;
    bool has_text = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == "--from" && i + 1 < args.size()) {
            request.source_lang = args[++i];
        } else if (arg == "--to" && i + 1 < args.size()) {
            request.target_lang = args[++i];
        } else if (arg == "--text" && i + 1 < args.size()) {
            request.text = args[++i];
            has_text = true;
        } else if (arg == "--auto") {
            request.auto_detect = true;
        } else if (arg == "--models-dir" && i + 1 < args.size()) {
            config.models_directory = args[++i];
        } else {
            std::cerr << "Error: unknown or incomplete option '" << arg << "'\n";
            return 2;
        }
    }

    if (!has_text) {
        request.text = ReadStdin();
    }

    lingohimal::core::TranslationEngine engine(config);
    const auto result = engine.Translate(request);
    if (!result.Ok()) {
        std::cerr << "Error: " << result.error.message << '\n';
        return 1;
    }

    std::cout << result.value.translated_text << '\n';
    return 0;
}

int HandleDetect(const std::vector<std::string>& args) {
    std::string text;
    bool has_text = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--text" && i + 1 < args.size()) {
            text = args[++i];
            has_text = true;
        } else {
            std::cerr << "Error: unknown option '" << args[i] << "'\n";
            return 2;
        }
    }
    if (!has_text) {
        text = ReadStdin();
    }
    const auto detected = lingohimal::language::DetectLanguage(text);
    std::cout << detected.language_code << " (confidence=" << detected.confidence
              << ", mixed=" << (detected.is_mixed ? "true" : "false") << ")\n";
    return 0;
}

int HandleModels(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cerr << "Error: expected models subcommand (list, import, verify)\n";
        return 2;
    }

    const std::string& sub = args[0];
    std::string models_dir = "models";
    std::string import_src;

    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--dir" && i + 1 < args.size()) {
            models_dir = args[++i];
        } else if (sub == "import" && import_src.empty()) {
            import_src = args[i];
        } else {
            std::cerr << "Error: unexpected argument '" << args[i] << "'\n";
            return 2;
        }
    }

    lingohimal::models::ModelManager manager(models_dir);

    if (sub == "list") {
        const auto listed = manager.ListModels();
        if (!listed.Ok()) {
            std::cerr << "Error: " << listed.error.message << '\n';
            return 1;
        }
        if (listed.value.empty()) {
            std::cout << "No models found in '" << models_dir << "'.\n";
            return 0;
        }
        for (const auto& m : listed.value) {
            std::cout << m.id << " [" << m.source_lang << "->" << m.target_lang
                      << "] v" << m.version << " (" << m.backend << ")\n";
        }
        return 0;
    }

    if (sub == "import") {
        if (import_src.empty()) {
            std::cerr << "Error: models import requires a source directory path.\n";
            return 2;
        }
        const auto imported = manager.ImportModel(import_src);
        if (!imported.Ok()) {
            std::cerr << "Error: " << imported.error.message << '\n';
            return 1;
        }
        std::cout << "Imported model '" << imported.value.id << "' ("
                  << imported.value.source_lang << "->" << imported.value.target_lang << ").\n";
        return 0;
    }

    if (sub == "verify") {
        const auto listed = manager.ListModels();
        if (!listed.Ok()) {
            std::cerr << "Error: " << listed.error.message << '\n';
            return 1;
        }
        int failures = 0;
        for (const auto& m : listed.value) {
            const auto err = manager.VerifyModel(m);
            if (!err.Ok()) {
                std::cerr << "FAIL " << m.id << ": " << err.message << '\n';
                ++failures;
            } else {
                std::cout << "OK   " << m.id << '\n';
            }
        }
        return failures == 0 ? 0 : 1;
    }

    std::cerr << "Error: unknown models subcommand '" << sub << "'\n";
    return 2;
}

int RunInteractiveMenu() {
    std::cout << "LingoHimal " << LINGOHIMAL_VERSION << " (Interactive CLI)\n\n";
    while (true) {
        std::cout << "Choose an option:\n"
                  << "  1) Translate text\n"
                  << "  2) Detect language\n"
                  << "  3) List audio devices\n"
                  << "  4) List local models\n"
                  << "  5) Help\n"
                  << "  0) Exit\n"
                  << "\nSelection: " << std::flush;

        std::string choice;
        if (!std::getline(std::cin, choice)) {
            return 0;
        }

        if (choice == "0" || choice == "exit" || choice == "quit") {
            return 0;
        } else if (choice == "1") {
            std::string from_lang;
            std::string to_lang;
            std::string text;
            std::cout << "Source language (auto, en, ne) [auto]: " << std::flush;
            std::getline(std::cin, from_lang);
            if (from_lang.empty()) {
                from_lang = "auto";
            }
            std::cout << "Target language (en, ne) [ne]: " << std::flush;
            std::getline(std::cin, to_lang);
            if (to_lang.empty()) {
                to_lang = "ne";
            }
            std::cout << "Text: " << std::flush;
            std::getline(std::cin, text);
            HandleTranslate({"--from", from_lang, "--to", to_lang, "--text", text});
            std::cout << '\n';
        } else if (choice == "2") {
            std::string text;
            std::cout << "Text: " << std::flush;
            std::getline(std::cin, text);
            HandleDetect({"--text", text});
            std::cout << '\n';
        } else if (choice == "3") {
            const auto inputs = lingohimal::audio::ListInputDevices();
            const auto outputs = lingohimal::audio::ListOutputDevices();
            std::cout << "\nInput devices (microphones):\n";
            for (const auto& d : inputs) {
                std::cout << "  [" << d.id << "] " << d.name
                          << (d.is_default ? " (default)" : "") << '\n';
            }
            std::cout << "\nOutput devices (speakers / virtual mic):\n";
            for (const auto& d : outputs) {
                std::cout << "  [" << d.id << "] " << d.name
                          << (d.is_default ? " (default)" : "") << '\n';
            }
            std::cout << '\n';
        } else if (choice == "4") {
            HandleModels({"list"});
            std::cout << '\n';
        } else if (choice == "5") {
            PrintHelp();
            std::cout << '\n';
        } else {
            std::cout << "Invalid option. Enter 0 through 5.\n\n";
        }
    }
}

} /* namespace */

int main(int argc, char* argv[]) {
    if (argc < 2) {
        return RunInteractiveMenu();
    }

    const std::string command = argv[1];
    std::vector<std::string> rest;
    for (int i = 2; i < argc; ++i) {
        rest.emplace_back(argv[i]);
    }

    if (command == "--help" || command == "-h" || command == "help") {
        PrintHelp();
        return 0;
    }
    if (command == "--version" || command == "-v") {
        std::cout << "LingoHimal " << LINGOHIMAL_VERSION << '\n';
        return 0;
    }
    if (command == "translate") {
        return HandleTranslate(rest);
    }
    if (command == "detect") {
        return HandleDetect(rest);
    }
    if (command == "models") {
        return HandleModels(rest);
    }
    if (command == "devices") {
        const auto inputs = lingohimal::audio::ListInputDevices();
        const auto outputs = lingohimal::audio::ListOutputDevices();

        std::cout << "Input devices (microphones):\n";
        if (inputs.empty()) {
            std::cout << "  (none detected)\n";
        } else {
            for (const auto& d : inputs) {
                std::cout << "  [" << d.id << "] " << d.name
                          << (d.is_default ? " (default)" : "") << '\n';
            }
        }

        std::cout << "\nOutput devices (speakers / virtual mic):\n";
        if (outputs.empty()) {
            std::cout << "  (none detected)\n";
        } else {
            for (const auto& d : outputs) {
                std::cout << "  [" << d.id << "] " << d.name
                          << (d.is_default ? " (default)" : "") << '\n';
            }
        }

        const auto gpus = lingohimal::hardware::DetectGpus();
        std::cout << "\nCompute devices (GPUs):\n";
        if (gpus.empty()) {
            std::cout << "  (none detected; fallback: cpu)\n";
        } else {
            for (const auto& g : gpus) {
                std::cout << "  " << g.name << " (" << g.vendor << ", "
                          << g.dedicated_vram_mb << " MB VRAM, provider="
                          << g.recommended_provider << ")\n";
            }
        }
        std::cout << "Preferred provider: "
                  << lingohimal::hardware::SelectPreferredProvider(true) << '\n';
        return 0;
    }

    std::cerr << "Error: unknown command '" << command << "'. Run 'lingohimal --help'.\n";
    return 2;
}
