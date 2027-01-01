#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "lingohimal/audio/audio_devices.hpp"
#include "lingohimal/common/utf8.hpp"
#include "lingohimal/core/translation_engine.hpp"
#include "lingohimal/language/language_detector.hpp"
#include "lingohimal/translation/onnx_backend.hpp"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int IDC_SOURCE_LANG = 101;
constexpr int IDC_TARGET_LANG = 102;
constexpr int IDC_SWAP_BTN = 103;
constexpr int IDC_INPUT_EDIT = 104;
constexpr int IDC_OUTPUT_EDIT = 105;
constexpr int IDC_TRANSLATE_BTN = 106;
constexpr int IDC_COPY_BTN = 107;
constexpr int IDC_CLEAR_BTN = 108;
constexpr int IDC_OPEN_FILE_BTN = 109;
constexpr int IDC_SAVE_FILE_BTN = 110;
constexpr int IDC_IMPORT_BTN = 111;
constexpr int IDC_DOWNLOAD_BTN = 112;
constexpr int IDC_MODELS_BTN = 113;
constexpr int IDC_THEME_BTN = 114;
constexpr int IDC_COUNTER_LABEL = 115;
constexpr int IDC_STATUS_LABEL = 116;
constexpr int IDC_MIC_LABEL = 117;
constexpr int IDC_MIC_COMBO = 118;
constexpr int IDC_OUT_LABEL = 119;
constexpr int IDC_OUT_COMBO = 120;
constexpr int IDC_REFRESH_DEV_BTN = 121;
constexpr int IDC_LIVE_BTN = 122;
constexpr int IDC_PIN_BTN = 123;
constexpr int IDC_FONT_DOWN_BTN = 124;
constexpr int IDC_FONT_UP_BTN = 125;
constexpr int IDC_HISTORY_BTN = 126;
constexpr int IDC_AUTOTRANS_BTN = 127;
constexpr int IDC_ABOUT_BTN = 128;
constexpr int IDC_SAVE_AUDIO_BTN = 129;

constexpr std::size_t kMaxRecordedSamples = 16000U * 60U * 10U; /* 10 minutes at 16 kHz */

constexpr UINT_PTR TIMER_AUTOTRANSLATE = 1;
constexpr UINT_PTR TIMER_AUDIO_LEVEL = 2;
constexpr UINT AUTOTRANSLATE_DEBOUNCE_MS = 400;

struct HistoryEntry {
    std::string source_lang;
    std::string target_lang;
    std::string source_text;
    std::string target_text;
};

inline HMENU ControlId(int id) noexcept {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

struct ThemePalette {
    COLORREF bg;
    COLORREF surface;
    COLORREF text;
    COLORREF muted_text;
    COLORREF accent;
};

constexpr ThemePalette kDarkTheme{
    RGB(24, 28, 36),
    RGB(34, 40, 50),
    RGB(235, 240, 248),
    RGB(160, 172, 190),
    RGB(45, 160, 168),
};

constexpr ThemePalette kLightTheme{
    RGB(245, 247, 250),
    RGB(255, 255, 255),
    RGB(24, 30, 40),
    RGB(96, 108, 124),
    RGB(28, 128, 138),
};

struct AppState {
    lingohimal::core::TranslationEngine engine;
    bool dark_mode = true;
    HBRUSH bg_brush = nullptr;
    HBRUSH surface_brush = nullptr;
    HWND source_combo = nullptr;
    HWND target_combo = nullptr;
    HWND mic_label = nullptr;
    HWND mic_combo = nullptr;
    HWND out_label = nullptr;
    HWND out_combo = nullptr;
    HWND refresh_dev_btn = nullptr;
    HWND live_btn = nullptr;
    HWND pin_btn = nullptr;
    HWND font_down_btn = nullptr;
    HWND font_up_btn = nullptr;
    HWND history_btn = nullptr;
    HWND autotrans_btn = nullptr;
    HWND about_btn = nullptr;
    bool live_active = false;
    HWAVEIN wave_in = nullptr;
    WAVEHDR wave_hdr{};
    std::vector<std::int16_t> audio_buf;
    std::vector<std::int16_t> recorded_pcm;
    bool pinned = false;
    bool auto_translate = false;
    bool save_history = true;
    int text_font_px = 16;
    std::vector<HistoryEntry> history;
    HWND input_edit = nullptr;
    HWND output_edit = nullptr;
    HWND counter_label = nullptr;
    HWND status_label = nullptr;
    HWND theme_btn = nullptr;
    HFONT ui_font = nullptr;
    HFONT text_font = nullptr;

    const ThemePalette& Theme() const noexcept {
        return dark_mode ? kDarkTheme : kLightTheme;
    }

    void RebuildBrushes() {
        if (bg_brush) {
            DeleteObject(bg_brush);
        }
        if (surface_brush) {
            DeleteObject(surface_brush);
        }
        bg_brush = CreateSolidBrush(Theme().bg);
        surface_brush = CreateSolidBrush(Theme().surface);
    }
};

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(),
                                         static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                        out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
                                         static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
                        out.data(), size);
    return out;
}

std::wstring GetControlText(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) {
        return {};
    }
    std::wstring buf(static_cast<std::size_t>(len) + 1, L'\0');
    GetWindowTextW(hwnd, buf.data(), len + 1);
    buf.resize(static_cast<std::size_t>(len));
    return buf;
}

std::string GetSelectedLang(HWND combo) {
    const LRESULT idx = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (idx == 0) {
        return "auto";
    }
    if (idx == 1) {
        return "en";
    }
    if (idx == 2) {
        return "ne";
    }
    return "auto";
}

void UpdateCounters(AppState& state) {
    const std::string text = WideToUtf8(GetControlText(state.input_edit));
    const std::size_t chars = lingohimal::utf8::CountCodepoints(text);
    const std::size_t words = lingohimal::utf8::CountWords(text);
    const auto detected = lingohimal::language::DetectLanguage(text);

    std::wstring info = L"Chars: " + std::to_wstring(chars) +
                        L"  |  Words: " + std::to_wstring(words) +
                        L"  |  Detected: " + Utf8ToWide(detected.language_code);
    SetWindowTextW(state.counter_label, info.c_str());
}

void SetStatus(AppState& state, const std::string& message) {
    SetWindowTextW(state.status_label, Utf8ToWide(message).c_str());
}

void PopulateAudioDevices(AppState& state) {
    SendMessageW(state.mic_combo, CB_RESETCONTENT, 0, 0);
    SendMessageW(state.out_combo, CB_RESETCONTENT, 0, 0);

    const auto inputs = lingohimal::audio::ListInputDevices();
    if (inputs.empty()) {
        SendMessageW(state.mic_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(No microphone detected)"));
    } else {
        for (const auto& d : inputs) {
            SendMessageW(state.mic_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utf8ToWide(d.name).c_str()));
        }
    }
    SendMessageW(state.mic_combo, CB_SETCURSEL, 0, 0);

    const auto outputs = lingohimal::audio::ListOutputDevices();
    if (outputs.empty()) {
        SendMessageW(state.out_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(No output device detected)"));
    } else {
        for (const auto& d : outputs) {
            SendMessageW(state.out_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utf8ToWide(d.name).c_str()));
        }
    }
    SendMessageW(state.out_combo, CB_SETCURSEL, 0, 0);
}

void ApplyDarkTitleBar(HWND hwnd, bool dark) {
    const BOOL value = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &value, sizeof(value));
}

void UpdateTextFont(AppState& state) {
    HFONT new_font = CreateFontW(-state.text_font_px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Nirmala UI");
    if (new_font) {
        if (state.text_font) {
            DeleteObject(state.text_font);
        }
        state.text_font = new_font;
        SendMessageW(state.input_edit, WM_SETFONT, reinterpret_cast<WPARAM>(state.text_font), TRUE);
        SendMessageW(state.output_edit, WM_SETFONT, reinterpret_cast<WPARAM>(state.text_font), TRUE);
    }
}

void LoadPathIntoEditor(AppState& state, const std::filesystem::path& selected_path) {
    std::string ext = WideToUtf8(selected_path.extension().wstring());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool is_media = (ext == ".wav" || ext == ".mp3" || ext == ".m4a" ||
                           ext == ".flac" || ext == ".ogg" || ext == ".mp4" ||
                           ext == ".mkv" || ext == ".webm");
    if (is_media) {
        SetStatus(state, "Selected media file: " + WideToUtf8(selected_path.filename().wstring()) +
                             ". Load an offline speech recognition model (whisper.cpp) to transcribe and translate media.");
        return;
    }

    std::ifstream in(selected_path, std::ios::binary);
    if (!in) {
        SetStatus(state, "Failed to open selected file.");
        return;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string content = ss.str();
    if (!lingohimal::utf8::IsValid(content)) {
        SetStatus(state, "Selected file is not valid UTF-8.");
        return;
    }

    SetWindowTextW(state.input_edit, Utf8ToWide(content).c_str());
    UpdateCounters(state);
    SetStatus(state, "Loaded file: " + WideToUtf8(selected_path.filename().wstring()));
}

void ShowHistoryDialog(HWND owner, AppState& state) {
    if (state.history.empty()) {
        MessageBoxW(owner,
                    L"No translations recorded in this session yet.\n\n"
                    L"All history stays strictly local on your device.",
                    L"Translation History", MB_ICONINFORMATION | MB_OK);
        return;
    }
    std::ostringstream ss;
    for (std::size_t i = state.history.size(); i > 0; --i) {
        const auto& e = state.history[i - 1];
        ss << "[" << e.source_lang << " -> " << e.target_lang << "] "
           << e.source_text << "  =>  " << e.target_text << "\n\n";
    }
    MessageBoxW(owner, Utf8ToWide(ss.str()).c_str(),
                L"Translation History (Local Only)", MB_ICONINFORMATION | MB_OK);
}

void ShowAboutDialog(HWND owner, AppState& state) {
    const auto listed = state.engine.Models().ListModels();
    const std::size_t model_count = listed.Ok() ? listed.value.size() : 0;
    std::ostringstream ss;
    ss << "LingoHimal v" << LINGOHIMAL_VERSION << "\n"
       << "Offline-first, privacy-focused language translator.\n\n"
       << "Author: syntx (MIT License)\n"
       << "Repository: https://github.com/SyntX34/LingoHimal\n"
       << "Local models found: " << model_count << "\n\n"
       << "Shortcuts:\n"
       << "  Ctrl+Enter  Translate\n"
       << "  Ctrl+O      Open File or Media\n"
       << "  Ctrl+S      Save Output\n"
       << "  Ctrl+L      Clear\n"
       << "  Drag & Drop files directly onto the window.";
    MessageBoxW(owner, Utf8ToWide(ss.str()).c_str(),
                L"About LingoHimal", MB_ICONINFORMATION | MB_OK);
}

void HandleTranslate(AppState& state) {
    lingohimal::translation::TranslationRequest req;
    req.text = WideToUtf8(GetControlText(state.input_edit));
    req.source_lang = GetSelectedLang(state.source_combo);
    req.auto_detect = (req.source_lang == "auto");

    const LRESULT dst_idx = SendMessageW(state.target_combo, CB_GETCURSEL, 0, 0);
    req.target_lang = (dst_idx == 1) ? "en" : "ne";

    if (req.text.empty()) {
        SetWindowTextW(state.output_edit, L"");
        SetStatus(state, "Enter text or open a file to translate.");
        return;
    }

    const auto result = state.engine.Translate(req);
    if (!result.Ok()) {
        SetWindowTextW(state.output_edit, L"");
        SetStatus(state, result.error.message);
        return;
    }

    SetWindowTextW(state.output_edit, Utf8ToWide(result.value.translated_text).c_str());
    if (state.save_history) {
        state.history.push_back({result.value.detected_source_lang,
                                 result.value.target_lang,
                                 req.text,
                                 result.value.translated_text});
    }
    SetStatus(state, "Translated (" + result.value.detected_source_lang + " to " +
                         result.value.target_lang + ")");
}

void HandleCopy(HWND owner, AppState& state) {
    const std::wstring text = GetControlText(state.output_edit);
    if (text.empty()) {
        SetStatus(state, "Nothing to copy.");
        return;
    }
    if (!OpenClipboard(owner)) {
        return;
    }
    EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
            std::copy_n(text.c_str(), text.size() + 1, static_cast<wchar_t*>(dst));
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    SetStatus(state, "Copied translated text to clipboard.");
}

void HandleOpenFile(HWND owner, AppState& state) {
    wchar_t file_buf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter =
        L"Supported Files\0*.txt;*.md;*.csv;*.srt;*.vtt;*.json;*.wav;*.mp3;*.m4a;*.flac;*.ogg;*.mp4;*.mkv;*.webm\0"
        L"Documents (*.txt, *.md, *.csv, *.srt, *.vtt, *.json)\0*.txt;*.md;*.csv;*.srt;*.vtt;*.json\0"
        L"Audio & Video (*.wav, *.mp3, *.m4a, *.flac, *.ogg, *.mp4, *.mkv, *.webm)\0*.wav;*.mp3;*.m4a;*.flac;*.ogg;*.mp4;*.mkv;*.webm\0"
        L"All Files\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) {
        return;
    }

    LoadPathIntoEditor(state, std::filesystem::path(file_buf));
}

bool WriteWavFile(const std::filesystem::path& path,
                  const std::vector<std::int16_t>& samples,
                  std::uint32_t sample_rate_hz) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    const std::uint16_t channels = 1;
    const std::uint16_t bits_per_sample = 16;
    const std::uint32_t byte_rate = sample_rate_hz * channels * (bits_per_sample / 8);
    const std::uint16_t block_align = channels * (bits_per_sample / 8);
    const std::uint32_t data_size = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
    const std::uint32_t riff_size = 36 + data_size;

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riff_size), 4);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    const std::uint32_t fmt_size = 16;
    const std::uint16_t audio_format = 1;
    out.write(reinterpret_cast<const char*>(&fmt_size), 4);
    out.write(reinterpret_cast<const char*>(&audio_format), 2);
    out.write(reinterpret_cast<const char*>(&channels), 2);
    out.write(reinterpret_cast<const char*>(&sample_rate_hz), 4);
    out.write(reinterpret_cast<const char*>(&byte_rate), 4);
    out.write(reinterpret_cast<const char*>(&block_align), 2);
    out.write(reinterpret_cast<const char*>(&bits_per_sample), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&data_size), 4);
    if (!samples.empty()) {
        out.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(data_size));
    }
    return out.good();
}

void HandleSaveAudio(HWND owner, AppState& state) {
    if (state.recorded_pcm.empty()) {
        SetStatus(state, "No recorded audio yet. Click 'Start Live' to record from your microphone.");
        return;
    }

    wchar_t file_buf[MAX_PATH] = L"recording.wav";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"WAV Audio (*.wav)\0*.wav\0All Files\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"wav";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) {
        return;
    }

    const std::filesystem::path target_path(file_buf);
    if (!WriteWavFile(target_path, state.recorded_pcm, 16000)) {
        SetStatus(state, "Failed to write WAV recording.");
        return;
    }
    const double seconds = static_cast<double>(state.recorded_pcm.size()) / 16000.0;
    SetStatus(state, "Saved " + std::to_string(static_cast<int>(seconds)) +
                         "s WAV recording: " + WideToUtf8(target_path.filename().wstring()));
}

void HandleSaveFile(HWND owner, AppState& state) {
    const std::string output_text = WideToUtf8(GetControlText(state.output_edit));
    const std::string source_text = WideToUtf8(GetControlText(state.input_edit));
    const std::string& to_save = output_text.empty() ? source_text : output_text;

    if (to_save.empty()) {
        SetStatus(state, "Nothing to save.");
        return;
    }

    wchar_t file_buf[MAX_PATH] = L"translated.txt";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Text Files (*.txt)\0*.txt\0Markdown (*.md)\0*.md\0All Files\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) {
        return;
    }

    std::ofstream out(std::filesystem::path(file_buf), std::ios::binary | std::ios::trunc);
    if (!out) {
        SetStatus(state, "Failed to write output file.");
        return;
    }
    out.write(to_save.data(), static_cast<std::streamsize>(to_save.size()));
    out.close();
    SetStatus(state, "Saved file: " + WideToUtf8(std::filesystem::path(file_buf).filename().wstring()));
}

void HandleImportModel(HWND owner, AppState& state) {
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = L"Select a model folder containing manifest.json";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) {
        return;
    }
    wchar_t path[MAX_PATH]{};
    const BOOL ok = SHGetPathFromIDListW(pidl, path);
    CoTaskMemFree(pidl);
    if (!ok) {
        return;
    }

    const auto imported = state.engine.Models().ImportModel(std::filesystem::path(path));
    if (!imported.Ok()) {
        SetStatus(state, "Import failed: " + imported.error.message);
        MessageBoxW(owner, Utf8ToWide(imported.error.message).c_str(),
                    L"Model Import Failed", MB_ICONERROR | MB_OK);
        return;
    }
    SetStatus(state, "Imported model: " + imported.value.id + " (" +
                         imported.value.source_lang + " to " + imported.value.target_lang + ")");
}

void HandleDownloadModel(HWND owner, AppState& state) {
    const int choice = MessageBoxW(
        owner,
        L"LingoHimal never makes hidden network requests.\n\n"
        L"Open the official open-source model repository (Hugging Face OPUS-MT / NLLB) "
        L"in your browser to download a Nepali/English or other language model pack?\n\n"
        L"After downloading, click 'Import Model' to install it offline.",
        L"Model Downloader",
        MB_ICONINFORMATION | MB_YESNO);
    if (choice == IDYES) {
        ShellExecuteW(owner, L"open",
                      L"https://huggingface.co/models?pipeline_tag=translation&language=ne",
                      nullptr, nullptr, SW_SHOWNORMAL);
        SetStatus(state, "Opened model repository in browser. Use 'Import Model' after downloading.");
    }
}

void HandleListModels(HWND owner, AppState& state) {
    const auto listed = state.engine.Models().ListModels();
    if (!listed.Ok()) {
        MessageBoxW(owner, Utf8ToWide(listed.error.message).c_str(),
                    L"Model Manager", MB_ICONERROR | MB_OK);
        return;
    }
    if (listed.value.empty()) {
        MessageBoxW(owner,
                    L"No local models found in the 'models' folder.\n\n"
                    L"Click 'Download Model' to fetch one, or 'Import Model' to add a local folder "
                    L"containing manifest.json.",
                    L"Model Manager", MB_ICONINFORMATION | MB_OK);
        return;
    }
    std::ostringstream msg;
    for (const auto& m : listed.value) {
        msg << m.id << " [" << m.source_lang << " -> " << m.target_lang
            << "] v" << m.version << " (" << m.backend << ")\n";
    }
    MessageBoxW(owner, Utf8ToWide(msg.str()).c_str(),
                L"Installed Local Models", MB_ICONINFORMATION | MB_OK);
}

HMENU BuildMenuBar() {
    HMENU bar = CreateMenu();

    HMENU file_menu = CreatePopupMenu();
    AppendMenuW(file_menu, MF_STRING, IDC_OPEN_FILE_BTN, L"&Open File or Media...\tCtrl+O");
    AppendMenuW(file_menu, MF_STRING, IDC_SAVE_FILE_BTN, L"&Save Output To File...\tCtrl+S");
    AppendMenuW(file_menu, MF_STRING, IDC_SAVE_AUDIO_BTN, L"Save &Recorded Audio (.wav)...");
    AppendMenuW(file_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file_menu, MF_STRING, IDC_HISTORY_BTN, L"&History...");
    AppendMenuW(file_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file_menu, MF_STRING, 9001, L"E&xit");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file_menu), L"&File");

    HMENU edit_menu = CreatePopupMenu();
    AppendMenuW(edit_menu, MF_STRING, IDC_TRANSLATE_BTN, L"&Translate\tCtrl+Enter");
    AppendMenuW(edit_menu, MF_STRING, IDC_COPY_BTN, L"&Copy Output");
    AppendMenuW(edit_menu, MF_STRING, IDC_CLEAR_BTN, L"C&lear All\tCtrl+L");
    AppendMenuW(edit_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit_menu, MF_STRING, IDC_AUTOTRANS_BTN, L"&Toggle Auto-Translate (400ms)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit_menu), L"&Edit");

    HMENU models_menu = CreatePopupMenu();
    AppendMenuW(models_menu, MF_STRING, IDC_IMPORT_BTN, L"&Import Local Model...");
    AppendMenuW(models_menu, MF_STRING, IDC_DOWNLOAD_BTN, L"&Download Model (Browser)...");
    AppendMenuW(models_menu, MF_STRING, IDC_MODELS_BTN, L"&Installed Models...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(models_menu), L"&Models");

    HMENU audio_menu = CreatePopupMenu();
    AppendMenuW(audio_menu, MF_STRING, IDC_REFRESH_DEV_BTN, L"&Refresh Audio Devices");
    AppendMenuW(audio_menu, MF_STRING, IDC_LIVE_BTN, L"Toggle &Live Translation");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(audio_menu), L"&Audio");

    HMENU view_menu = CreatePopupMenu();
    AppendMenuW(view_menu, MF_STRING, IDC_THEME_BTN, L"Toggle &Dark / Light Theme");
    AppendMenuW(view_menu, MF_STRING, IDC_PIN_BTN, L"Toggle &Always on Top");
    AppendMenuW(view_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(view_menu, MF_STRING, IDC_FONT_UP_BTN, L"Increase Font Size (&A+)");
    AppendMenuW(view_menu, MF_STRING, IDC_FONT_DOWN_BTN, L"Decrease Font Size (&A-)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view_menu), L"&View");

    HMENU help_menu = CreatePopupMenu();
    AppendMenuW(help_menu, MF_STRING, IDC_ABOUT_BTN, L"&About LingoHimal...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help_menu), L"&Help");

    return bar;
}

void LayoutControls(HWND hwnd, AppState& state) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int pad = 18;
    const int gap = 14;
    const int top_y = 14;
    const int row_h = 30;
    const int audio_y = top_y + row_h + 10;
    const int btn_h = 34;
    const int counter_h = 22;
    const int status_h = 22;

    const int pane_top = audio_y + row_h + 14;
    const int status_y = height - status_h - 10;
    const int btn_y = status_y - btn_h - 10;
    const int pane_h = std::max(100, btn_y - pane_top - 12);
    const int pane_w = std::max(140, (width - (pad * 2) - gap) / 2);

    HDWP hdwp = BeginDeferWindowPos(12);
    auto place = [&](HWND ctrl, int x, int y, int w, int h) {
        if (ctrl && hdwp) {
            hdwp = DeferWindowPos(hdwp, ctrl, nullptr, x, y, w, h,
                                  SWP_NOZORDER | SWP_NOACTIVATE);
        }
    };

    place(state.source_combo, pad, top_y, 150, 220);
    place(GetDlgItem(hwnd, IDC_SWAP_BTN), pad + 160, top_y, 66, row_h);
    place(state.target_combo, pad + 236, top_y, 150, 220);
    place(state.live_btn, width - pad - 120, top_y, 120, row_h);

    const int label_mic_w = 34;
    const int label_out_w = 54;
    const int combo_space = std::max(140, (width - (pad * 2) - label_mic_w - label_out_w - 28) / 2);
    place(state.mic_label, pad, audio_y + 5, label_mic_w, 22);
    place(state.mic_combo, pad + label_mic_w + 4, audio_y, combo_space, 220);
    const int out_x = pad + label_mic_w + 4 + combo_space + 14;
    place(state.out_label, out_x, audio_y + 5, label_out_w, 22);
    place(state.out_combo, out_x + label_out_w + 4, audio_y, combo_space, 220);

    place(state.input_edit, pad, pane_top, pane_w, pane_h);
    place(state.output_edit, pad + pane_w + gap, pane_top, pane_w, pane_h);

    place(state.counter_label, pad, btn_y + 7, width - pad * 2 - 240, counter_h);
    place(GetDlgItem(hwnd, IDC_COPY_BTN), width - pad - 220, btn_y, 92, btn_h);
    place(GetDlgItem(hwnd, IDC_TRANSLATE_BTN), width - pad - 118, btn_y, 118, btn_h);

    place(state.status_label, pad, status_y, width - (pad * 2), status_h);

    if (hdwp) {
        EndDeferWindowPos(hdwp);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void ApplyFont(HWND hwnd, HFONT font) {
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

void ToggleTheme(HWND hwnd, AppState& state) {
    state.dark_mode = !state.dark_mode;
    state.RebuildBrushes();
    ApplyDarkTitleBar(hwnd, state.dark_mode);
    SetWindowTextW(state.theme_btn, state.dark_mode ? L"Light Mode" : L"Dark Mode");
    RedrawWindow(hwnd, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
        state = static_cast<AppState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        state->RebuildBrushes();

        state->ui_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        state->text_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Nirmala UI");

        state->source_combo = CreateWindowW(L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                            0, 0, 0, 0, hwnd,
                                            ControlId(IDC_SOURCE_LANG), cs->hInstance, nullptr);
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto Detect"));
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English (en)"));
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Nepali (ne)"));
        SendMessageW(state->source_combo, CB_SETCURSEL, 0, 0);

        HWND swap_btn = CreateWindowW(L"BUTTON", L"Swap",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      ControlId(IDC_SWAP_BTN), cs->hInstance, nullptr);

        state->target_combo = CreateWindowW(L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                            0, 0, 0, 0, hwnd,
                                            ControlId(IDC_TARGET_LANG), cs->hInstance, nullptr);
        SendMessageW(state->target_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Nepali (ne)"));
        SendMessageW(state->target_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English (en)"));
        SendMessageW(state->target_combo, CB_SETCURSEL, 0, 0);

        HWND import_btn = CreateWindowW(L"BUTTON", L"Import Model",
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        0, 0, 0, 0, hwnd,
                                        ControlId(IDC_IMPORT_BTN), cs->hInstance, nullptr);
        HWND download_btn = CreateWindowW(L"BUTTON", L"Download Model",
                                          WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                          0, 0, 0, 0, hwnd,
                                          ControlId(IDC_DOWNLOAD_BTN), cs->hInstance, nullptr);
        HWND models_btn = CreateWindowW(L"BUTTON", L"Models",
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        0, 0, 0, 0, hwnd,
                                        ControlId(IDC_MODELS_BTN), cs->hInstance, nullptr);
        state->theme_btn = CreateWindowW(L"BUTTON", L"Light Mode",
                                         WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_THEME_BTN), cs->hInstance, nullptr);

        state->mic_label = CreateWindowW(L"STATIC", L"Mic:",
                                         WS_CHILD | WS_VISIBLE,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_MIC_LABEL), cs->hInstance, nullptr);
        state->mic_combo = CreateWindowW(L"COMBOBOX", L"",
                                         WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_MIC_COMBO), cs->hInstance, nullptr);
        state->out_label = CreateWindowW(L"STATIC", L"Output:",
                                         WS_CHILD | WS_VISIBLE,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_OUT_LABEL), cs->hInstance, nullptr);
        state->out_combo = CreateWindowW(L"COMBOBOX", L"",
                                         WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_OUT_COMBO), cs->hInstance, nullptr);
        state->refresh_dev_btn = CreateWindowW(L"BUTTON", L"Refresh Devices",
                                               WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                               0, 0, 0, 0, hwnd,
                                               ControlId(IDC_REFRESH_DEV_BTN), cs->hInstance, nullptr);
        PopulateAudioDevices(*state);

        state->input_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL,
                                            0, 0, 0, 0, hwnd,
                                            ControlId(IDC_INPUT_EDIT), cs->hInstance, nullptr);
        state->output_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                                             0, 0, 0, 0, hwnd,
                                             ControlId(IDC_OUTPUT_EDIT), cs->hInstance, nullptr);

        state->counter_label = CreateWindowW(L"STATIC", L"Chars: 0  |  Words: 0  |  Detected: und",
                                             WS_CHILD | WS_VISIBLE,
                                             0, 0, 0, 0, hwnd,
                                             ControlId(IDC_COUNTER_LABEL), cs->hInstance, nullptr);

        HWND translate_btn = CreateWindowW(L"BUTTON", L"Translate",
                                           WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                           0, 0, 0, 0, hwnd,
                                           ControlId(IDC_TRANSLATE_BTN), cs->hInstance, nullptr);
        HWND copy_btn = CreateWindowW(L"BUTTON", L"Copy",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      ControlId(IDC_COPY_BTN), cs->hInstance, nullptr);
        HWND clear_btn = CreateWindowW(L"BUTTON", L"Clear",
                                       WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       0, 0, 0, 0, hwnd,
                                       ControlId(IDC_CLEAR_BTN), cs->hInstance, nullptr);
        HWND open_btn = CreateWindowW(L"BUTTON", L"Open File",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      ControlId(IDC_OPEN_FILE_BTN), cs->hInstance, nullptr);
        HWND save_btn = CreateWindowW(L"BUTTON", L"Save To File",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      ControlId(IDC_SAVE_FILE_BTN), cs->hInstance, nullptr);
        state->live_btn = CreateWindowW(L"BUTTON", L"Start Live",
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        0, 0, 0, 0, hwnd,
                                        ControlId(IDC_LIVE_BTN), cs->hInstance, nullptr);
        state->history_btn = CreateWindowW(L"BUTTON", L"History",
                                           WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                           0, 0, 0, 0, hwnd,
                                           ControlId(IDC_HISTORY_BTN), cs->hInstance, nullptr);
        state->autotrans_btn = CreateWindowW(L"BUTTON", L"Auto: Off",
                                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                             0, 0, 0, 0, hwnd,
                                             ControlId(IDC_AUTOTRANS_BTN), cs->hInstance, nullptr);
        state->font_down_btn = CreateWindowW(L"BUTTON", L"A-",
                                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                             0, 0, 0, 0, hwnd,
                                             ControlId(IDC_FONT_DOWN_BTN), cs->hInstance, nullptr);
        state->font_up_btn = CreateWindowW(L"BUTTON", L"A+",
                                           WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                           0, 0, 0, 0, hwnd,
                                           ControlId(IDC_FONT_UP_BTN), cs->hInstance, nullptr);
        state->pin_btn = CreateWindowW(L"BUTTON", L"Pin",
                                       WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       0, 0, 0, 0, hwnd,
                                       ControlId(IDC_PIN_BTN), cs->hInstance, nullptr);
        state->about_btn = CreateWindowW(L"BUTTON", L"About",
                                         WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                         0, 0, 0, 0, hwnd,
                                         ControlId(IDC_ABOUT_BTN), cs->hInstance, nullptr);

        state->status_label = CreateWindowW(L"STATIC",
                                            L"Ready (offline). Use 'Download Model' or 'Import Model' to enable translation.",
                                            WS_CHILD | WS_VISIBLE,
                                            0, 0, 0, 0, hwnd,
                                            ControlId(IDC_STATUS_LABEL), cs->hInstance, nullptr);

        ApplyFont(state->source_combo, state->ui_font);
        ApplyFont(swap_btn, state->ui_font);
        ApplyFont(state->target_combo, state->ui_font);
        ApplyFont(import_btn, state->ui_font);
        ApplyFont(download_btn, state->ui_font);
        ApplyFont(models_btn, state->ui_font);
        ApplyFont(state->theme_btn, state->ui_font);
        ApplyFont(state->mic_label, state->ui_font);
        ApplyFont(state->mic_combo, state->ui_font);
        ApplyFont(state->out_label, state->ui_font);
        ApplyFont(state->out_combo, state->ui_font);
        ApplyFont(state->refresh_dev_btn, state->ui_font);
        ApplyFont(state->input_edit, state->text_font);
        ApplyFont(state->output_edit, state->text_font);
        ApplyFont(state->counter_label, state->ui_font);
        ApplyFont(translate_btn, state->ui_font);
        ApplyFont(copy_btn, state->ui_font);
        ApplyFont(clear_btn, state->ui_font);
        ApplyFont(open_btn, state->ui_font);
        ApplyFont(save_btn, state->ui_font);
        ApplyFont(state->live_btn, state->ui_font);
        ApplyFont(state->history_btn, state->ui_font);
        ApplyFont(state->autotrans_btn, state->ui_font);
        ApplyFont(state->font_down_btn, state->ui_font);
        ApplyFont(state->font_up_btn, state->ui_font);
        ApplyFont(state->pin_btn, state->ui_font);
        ApplyFont(state->about_btn, state->ui_font);
        ApplyFont(state->status_label, state->ui_font);

        SetMenu(hwnd, BuildMenuBar());
        ApplyDarkTitleBar(hwnd, state->dark_mode);
        DragAcceptFiles(hwnd, TRUE);
        LayoutControls(hwnd, *state);
        return 0;
    }

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lparam);
        mmi->ptMinTrackSize.x = 1060;
        mmi->ptMinTrackSize.y = 500;
        return 0;
    }

    case WM_DROPFILES:
        if (state) {
            auto hdrop = reinterpret_cast<HDROP>(wparam);
            wchar_t path[MAX_PATH]{};
            if (DragQueryFileW(hdrop, 0, path, MAX_PATH) > 0) {
                LoadPathIntoEditor(*state, std::filesystem::path(path));
            }
            DragFinish(hdrop);
            return 0;
        }
        break;

    case WM_TIMER:
        if (state && wparam == TIMER_AUTOTRANSLATE) {
            KillTimer(hwnd, TIMER_AUTOTRANSLATE);
            if (state->auto_translate) {
                HandleTranslate(*state);
            }
            return 0;
        }
        if (state && wparam == TIMER_AUDIO_LEVEL && state->live_active && state->wave_in) {
            if (state->wave_hdr.dwFlags & WHDR_DONE) {
                int peak = 0;
                for (std::int16_t s : state->audio_buf) {
                    const int v = s < 0 ? -static_cast<int>(s) : static_cast<int>(s);
                    if (v > peak) {
                        peak = v;
                    }
                }
                const int pct = (peak * 100) / 32767;
                if (state->recorded_pcm.size() + state->audio_buf.size() <= kMaxRecordedSamples) {
                    state->recorded_pcm.insert(state->recorded_pcm.end(),
                                               state->audio_buf.begin(),
                                               state->audio_buf.end());
                }
                const int rec_sec = static_cast<int>(state->recorded_pcm.size() / 16000U);
                const std::string tag = (pct >= 4) ? "SPEAKING" : "silent";
                SetStatus(*state, "Recording (" + std::to_string(rec_sec) + "s) | Mic: " +
                                      std::to_string(pct) + "% [" + tag + "]");
                waveInUnprepareHeader(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                state->wave_hdr = WAVEHDR{};
                state->wave_hdr.lpData = reinterpret_cast<LPSTR>(state->audio_buf.data());
                state->wave_hdr.dwBufferLength = static_cast<DWORD>(state->audio_buf.size() * sizeof(std::int16_t));
                waveInPrepareHeader(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                waveInAddBuffer(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
            }
            return 0;
        }
        break;

    case WM_ERASEBKGND:
        if (state && state->bg_brush) {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wparam), &rc, state->bg_brush);
            return 1;
        }
        break;

    case WM_SIZE:
        if (state) {
            LayoutControls(hwnd, *state);
        }
        return 0;

    case WM_COMMAND: {
        if (!state) {
            return 0;
        }
        const int id = LOWORD(wparam);
        const int code = HIWORD(wparam);
        if (id == IDC_INPUT_EDIT && code == EN_CHANGE) {
            UpdateCounters(*state);
            if (state->auto_translate) {
                KillTimer(hwnd, TIMER_AUTOTRANSLATE);
                SetTimer(hwnd, TIMER_AUTOTRANSLATE, AUTOTRANSLATE_DEBOUNCE_MS, nullptr);
            }
        } else if (id == IDC_TRANSLATE_BTN) {
            HandleTranslate(*state);
        } else if (id == IDC_COPY_BTN) {
            HandleCopy(hwnd, *state);
        } else if (id == IDC_CLEAR_BTN) {
            SetWindowTextW(state->input_edit, L"");
            SetWindowTextW(state->output_edit, L"");
            UpdateCounters(*state);
            SetStatus(*state, "Cleared.");
        } else if (id == IDC_OPEN_FILE_BTN) {
            HandleOpenFile(hwnd, *state);
        } else if (id == IDC_SAVE_FILE_BTN) {
            HandleSaveFile(hwnd, *state);
        } else if (id == IDC_SAVE_AUDIO_BTN) {
            HandleSaveAudio(hwnd, *state);
        } else if (id == IDC_SWAP_BTN) {
            const LRESULT src_idx = SendMessageW(state->source_combo, CB_GETCURSEL, 0, 0);
            const LRESULT dst_idx = SendMessageW(state->target_combo, CB_GETCURSEL, 0, 0);
            if (src_idx == 1) {
                SendMessageW(state->source_combo, CB_SETCURSEL, 2, 0);
                SendMessageW(state->target_combo, CB_SETCURSEL, 1, 0);
            } else if (src_idx == 2) {
                SendMessageW(state->source_combo, CB_SETCURSEL, 1, 0);
                SendMessageW(state->target_combo, CB_SETCURSEL, 0, 0);
            } else {
                SendMessageW(state->target_combo, CB_SETCURSEL, dst_idx == 0 ? 1 : 0, 0);
            }
        } else if (id == IDC_IMPORT_BTN) {
            HandleImportModel(hwnd, *state);
        } else if (id == IDC_DOWNLOAD_BTN) {
            HandleDownloadModel(hwnd, *state);
        } else if (id == IDC_MODELS_BTN) {
            HandleListModels(hwnd, *state);
        } else if (id == IDC_THEME_BTN) {
            ToggleTheme(hwnd, *state);
        } else if (id == IDC_REFRESH_DEV_BTN) {
            PopulateAudioDevices(*state);
            SetStatus(*state, "Audio input/output devices refreshed.");
        } else if (id == IDC_MIC_COMBO && code == CBN_SELCHANGE) {
            SetStatus(*state, "Selected input mic: " + WideToUtf8(GetControlText(state->mic_combo)));
        } else if (id == IDC_OUT_COMBO && code == CBN_SELCHANGE) {
            SetStatus(*state, "Selected output device: " + WideToUtf8(GetControlText(state->out_combo)));
        } else if (id == IDC_LIVE_BTN) {
            state->live_active = !state->live_active;
            SetWindowTextW(state->live_btn, state->live_active ? L"Stop Live" : L"Start Live");
            if (state->live_active) {
                WAVEFORMATEX fmt{};
                fmt.wFormatTag = WAVE_FORMAT_PCM;
                fmt.nChannels = 1;
                fmt.nSamplesPerSec = 16000;
                fmt.wBitsPerSample = 16;
                fmt.nBlockAlign = 2;
                fmt.nAvgBytesPerSec = 32000;
                const LRESULT dev_sel = SendMessageW(state->mic_combo, CB_GETCURSEL, 0, 0);
                const UINT dev_id = dev_sel >= 0 ? static_cast<UINT>(dev_sel) : WAVE_MAPPER;
                if (waveInOpen(&state->wave_in, dev_id, &fmt, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
                    state->recorded_pcm.clear();
                    state->audio_buf.assign(3200, 0);
                    state->wave_hdr = WAVEHDR{};
                    state->wave_hdr.lpData = reinterpret_cast<LPSTR>(state->audio_buf.data());
                    state->wave_hdr.dwBufferLength = static_cast<DWORD>(state->audio_buf.size() * sizeof(std::int16_t));
                    waveInPrepareHeader(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                    waveInAddBuffer(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                    waveInStart(state->wave_in);
                    SetTimer(hwnd, TIMER_AUDIO_LEVEL, 120, nullptr);
                    SetStatus(*state, "Live mic capture started. Speak to test input level.");
                } else {
                    state->live_active = false;
                    SetWindowTextW(state->live_btn, L"Start Live");
                    SetStatus(*state, "Failed to open selected microphone.");
                }
            } else {
                KillTimer(hwnd, TIMER_AUDIO_LEVEL);
                if (state->wave_in) {
                    waveInStop(state->wave_in);
                    waveInReset(state->wave_in);
                    waveInUnprepareHeader(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                    waveInClose(state->wave_in);
                    state->wave_in = nullptr;
                }
                const int rec_sec = static_cast<int>(state->recorded_pcm.size() / 16000U);
                SetStatus(*state, "Recording stopped (" + std::to_string(rec_sec) +
                                      "s captured). Use File -> Save Recorded Audio (.wav) to save.");
            }
        } else if (id == IDC_HISTORY_BTN) {
            ShowHistoryDialog(hwnd, *state);
        } else if (id == IDC_AUTOTRANS_BTN) {
            state->auto_translate = !state->auto_translate;
            SetWindowTextW(state->autotrans_btn, state->auto_translate ? L"Auto: On" : L"Auto: Off");
            SetStatus(*state, state->auto_translate ? "Auto-translate enabled (400ms debounce)." : "Auto-translate disabled.");
        } else if (id == IDC_FONT_DOWN_BTN) {
            state->text_font_px = std::max(12, state->text_font_px - 2);
            UpdateTextFont(*state);
        } else if (id == IDC_FONT_UP_BTN) {
            state->text_font_px = std::min(32, state->text_font_px + 2);
            UpdateTextFont(*state);
        } else if (id == IDC_PIN_BTN) {
            state->pinned = !state->pinned;
            SetWindowPos(hwnd, state->pinned ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SetWindowTextW(state->pin_btn, state->pinned ? L"Unpin" : L"Pin");
            SetStatus(*state, state->pinned ? "Window pinned on top." : "Window unpinned.");
        } else if (id == IDC_ABOUT_BTN) {
            ShowAboutDialog(hwnd, *state);
        } else if (id == 9001) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }

    case WM_CTLCOLORSTATIC:
        if (state && state->bg_brush) {
            auto hdc = reinterpret_cast<HDC>(wparam);
            auto ctrl = reinterpret_cast<HWND>(lparam);
            if (ctrl == state->output_edit) {
                SetTextColor(hdc, state->Theme().text);
                SetBkColor(hdc, state->Theme().surface);
                return reinterpret_cast<LRESULT>(state->surface_brush);
            }
            SetTextColor(hdc, state->Theme().muted_text);
            SetBkColor(hdc, state->Theme().bg);
            return reinterpret_cast<LRESULT>(state->bg_brush);
        }
        break;

    case WM_CTLCOLOREDIT:
        if (state && state->surface_brush) {
            auto hdc = reinterpret_cast<HDC>(wparam);
            SetTextColor(hdc, state->Theme().text);
            SetBkColor(hdc, state->Theme().surface);
            return reinterpret_cast<LRESULT>(state->surface_brush);
        }
        break;

    case WM_DESTROY:
        if (state) {
            KillTimer(hwnd, TIMER_AUDIO_LEVEL);
            if (state->wave_in) {
                waveInStop(state->wave_in);
                waveInReset(state->wave_in);
                waveInUnprepareHeader(state->wave_in, &state->wave_hdr, sizeof(WAVEHDR));
                waveInClose(state->wave_in);
                state->wave_in = nullptr;
            }
            if (state->ui_font) {
                DeleteObject(state->ui_font);
            }
            if (state->text_font) {
                DeleteObject(state->text_font);
            }
            if (state->bg_brush) {
                DeleteObject(state->bg_brush);
            }
            if (state->surface_brush) {
                DeleteObject(state->surface_brush);
            }
        }
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

} /* namespace */

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_cmd) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    AppState state;
    state.engine.RegisterBackend(std::make_shared<lingohimal::translation::OnnxTranslationBackend>());
    const auto startup_models = state.engine.Models().ListModels();
    if (startup_models.Ok()) {
        for (const auto& m : startup_models.value) {
            state.engine.LoadModel(m);
        }
    }

    const wchar_t* class_name = L"LingoHimalWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = class_name;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, class_name, L"LingoHimal 0.3.0 Offline Language Translator",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1080, 640,
        nullptr, nullptr, instance, &state);
    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, show_cmd);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
