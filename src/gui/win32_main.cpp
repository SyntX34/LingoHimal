#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "lingohimal/common/utf8.hpp"
#include "lingohimal/core/translation_engine.hpp"
#include "lingohimal/language/language_detector.hpp"

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>

#include <algorithm>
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
constexpr int IDC_IMPORT_BTN = 109;
constexpr int IDC_MODELS_BTN = 110;
constexpr int IDC_COUNTER_LABEL = 111;
constexpr int IDC_STATUS_LABEL = 112;

struct AppState {
    lingohimal::core::TranslationEngine engine;
    HWND source_combo = nullptr;
    HWND target_combo = nullptr;
    HWND input_edit = nullptr;
    HWND output_edit = nullptr;
    HWND counter_label = nullptr;
    HWND status_label = nullptr;
    HFONT ui_font = nullptr;
    HFONT mono_font = nullptr;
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

void HandleTranslate(AppState& state) {
    lingohimal::translation::TranslationRequest req;
    req.text = WideToUtf8(GetControlText(state.input_edit));
    req.source_lang = GetSelectedLang(state.source_combo);
    req.auto_detect = (req.source_lang == "auto");

    const LRESULT dst_idx = SendMessageW(state.target_combo, CB_GETCURSEL, 0, 0);
    req.target_lang = (dst_idx == 1) ? "en" : "ne";

    if (req.text.empty()) {
        SetWindowTextW(state.output_edit, L"");
        SetStatus(state, "Enter text to translate.");
        return;
    }

    const auto result = state.engine.Translate(req);
    if (!result.Ok()) {
        SetWindowTextW(state.output_edit, L"");
        SetStatus(state, result.error.message);
        return;
    }

    SetWindowTextW(state.output_edit, Utf8ToWide(result.value.translated_text).c_str());
    SetStatus(state, "Translated (" + result.value.detected_source_lang + " to " +
                         result.value.target_lang + ")");
}

void HandleCopy(HWND owner, AppState& state) {
    const std::wstring text = GetControlText(state.output_edit);
    if (text.empty()) {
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
                    L"Click 'Import Model' to add a model directory containing manifest.json.",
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

void LayoutControls(HWND hwnd, AppState& state) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    const int pad = 16;
    const int top_bar_y = 14;
    const int top_bar_h = 30;
    const int status_h = 24;
    const int btn_row_h = 34;

    const int pane_top = top_bar_y + top_bar_h + 14;
    const int btn_row_y = height - status_h - btn_row_h - 14;
    const int counter_y = btn_row_y - 24;
    const int pane_h = counter_y - pane_top - 8;
    const int pane_w = (width - (pad * 3)) / 2;

    MoveWindow(state.source_combo, pad, top_bar_y, 160, 200, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDC_SWAP_BTN), pad + 172, top_bar_y, 70, top_bar_h, TRUE);
    MoveWindow(state.target_combo, pad + 254, top_bar_y, 160, 200, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDC_IMPORT_BTN), width - pad - 240, top_bar_y, 115, top_bar_h, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDC_MODELS_BTN), width - pad - 115, top_bar_y, 115, top_bar_h, TRUE);

    MoveWindow(state.input_edit, pad, pane_top, pane_w, pane_h > 60 ? pane_h : 60, TRUE);
    MoveWindow(state.output_edit, pad * 2 + pane_w, pane_top, pane_w, pane_h > 60 ? pane_h : 60, TRUE);

    MoveWindow(state.counter_label, pad, counter_y, width - pad * 2, 20, TRUE);

    MoveWindow(GetDlgItem(hwnd, IDC_TRANSLATE_BTN), pad, btn_row_y, 130, btn_row_h, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDC_COPY_BTN), pad + 142, btn_row_y, 100, btn_row_h, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDC_CLEAR_BTN), pad + 254, btn_row_y, 100, btn_row_h, TRUE);

    MoveWindow(state.status_label, pad, height - status_h - 6, width - pad * 2, status_h, TRUE);
}

void ApplyFont(HWND hwnd, HFONT font) {
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_CREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
        state = static_cast<AppState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));

        state->ui_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        state->mono_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Nirmala UI");

        state->source_combo = CreateWindowW(L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                            0, 0, 0, 0, hwnd,
                                            reinterpret_cast<HMENU>(IDC_SOURCE_LANG), cs->hInstance, nullptr);
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto Detect"));
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English (en)"));
        SendMessageW(state->source_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Nepali (ne)"));
        SendMessageW(state->source_combo, CB_SETCURSEL, 0, 0);

        HWND swap_btn = CreateWindowW(L"BUTTON", L"Swap",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      reinterpret_cast<HMENU>(IDC_SWAP_BTN), cs->hInstance, nullptr);

        state->target_combo = CreateWindowW(L"COMBOBOX", L"",
                                            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                                            0, 0, 0, 0, hwnd,
                                            reinterpret_cast<HMENU>(IDC_TARGET_LANG), cs->hInstance, nullptr);
        SendMessageW(state->target_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Nepali (ne)"));
        SendMessageW(state->target_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English (en)"));
        SendMessageW(state->target_combo, CB_SETCURSEL, 0, 0);

        HWND import_btn = CreateWindowW(L"BUTTON", L"Import Model",
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        0, 0, 0, 0, hwnd,
                                        reinterpret_cast<HMENU>(IDC_IMPORT_BTN), cs->hInstance, nullptr);
        HWND models_btn = CreateWindowW(L"BUTTON", L"Models",
                                        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                        0, 0, 0, 0, hwnd,
                                        reinterpret_cast<HMENU>(IDC_MODELS_BTN), cs->hInstance, nullptr);

        state->input_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL,
                                            0, 0, 0, 0, hwnd,
                                            reinterpret_cast<HMENU>(IDC_INPUT_EDIT), cs->hInstance, nullptr);
        state->output_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                                             0, 0, 0, 0, hwnd,
                                             reinterpret_cast<HMENU>(IDC_OUTPUT_EDIT), cs->hInstance, nullptr);

        state->counter_label = CreateWindowW(L"STATIC", L"Chars: 0  |  Words: 0  |  Detected: und",
                                             WS_CHILD | WS_VISIBLE,
                                             0, 0, 0, 0, hwnd,
                                             reinterpret_cast<HMENU>(IDC_COUNTER_LABEL), cs->hInstance, nullptr);

        HWND translate_btn = CreateWindowW(L"BUTTON", L"Translate",
                                           WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                           0, 0, 0, 0, hwnd,
                                           reinterpret_cast<HMENU>(IDC_TRANSLATE_BTN), cs->hInstance, nullptr);
        HWND copy_btn = CreateWindowW(L"BUTTON", L"Copy",
                                      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      0, 0, 0, 0, hwnd,
                                      reinterpret_cast<HMENU>(IDC_COPY_BTN), cs->hInstance, nullptr);
        HWND clear_btn = CreateWindowW(L"BUTTON", L"Clear",
                                       WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                       0, 0, 0, 0, hwnd,
                                       reinterpret_cast<HMENU>(IDC_CLEAR_BTN), cs->hInstance, nullptr);

        state->status_label = CreateWindowW(L"STATIC",
                                            L"Ready (offline). Import a compatible model directory to enable translation.",
                                            WS_CHILD | WS_VISIBLE,
                                            0, 0, 0, 0, hwnd,
                                            reinterpret_cast<HMENU>(IDC_STATUS_LABEL), cs->hInstance, nullptr);

        ApplyFont(state->source_combo, state->ui_font);
        ApplyFont(swap_btn, state->ui_font);
        ApplyFont(state->target_combo, state->ui_font);
        ApplyFont(import_btn, state->ui_font);
        ApplyFont(models_btn, state->ui_font);
        ApplyFont(state->input_edit, state->mono_font);
        ApplyFont(state->output_edit, state->mono_font);
        ApplyFont(state->counter_label, state->ui_font);
        ApplyFont(translate_btn, state->ui_font);
        ApplyFont(copy_btn, state->ui_font);
        ApplyFont(clear_btn, state->ui_font);
        ApplyFont(state->status_label, state->ui_font);

        LayoutControls(hwnd, *state);
        return 0;
    }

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
        } else if (id == IDC_TRANSLATE_BTN) {
            HandleTranslate(*state);
        } else if (id == IDC_COPY_BTN) {
            HandleCopy(hwnd, *state);
        } else if (id == IDC_CLEAR_BTN) {
            SetWindowTextW(state->input_edit, L"");
            SetWindowTextW(state->output_edit, L"");
            UpdateCounters(*state);
            SetStatus(*state, "Cleared.");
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
        } else if (id == IDC_MODELS_BTN) {
            HandleListModels(hwnd, *state);
        }
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        auto hdc = reinterpret_cast<HDC>(wparam);
        SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }

    case WM_DESTROY:
        if (state) {
            if (state->ui_font) {
                DeleteObject(state->ui_font);
            }
            if (state->mono_font) {
                DeleteObject(state->mono_font);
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

    const wchar_t* class_name = L"LingoHimalWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = class_name;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(instance, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, class_name, L"LingoHimal — Offline Language Translator",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 920, 600,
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
