#pragma once
#include "Core/Digest.h"
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════════════════════════
//  TranslationTablePanel — çeviri tablosu düzenleyicisi (C2.10b)
//
//  translations.csv gibi bir CSV ızgara olarak düzenlenir: ilk sütun anahtar,
//  diğerleri diller (ilk satır dil kodları). Boş çeviri hücreleri vurgulanır,
//  her dilin eksik sayısı altta görünür; satır ve dil eklenir, satır silinir.
//  Kaydet CSV'yi yazar (gereken hücreler tırnaklı); editör çeviri dosyalarını
//  izlediği için sahnedeki yazılar hemen yenilenir.
// ══════════════════════════════════════════════════════════════════════════════
class TranslationTablePanel {
public:
    static std::vector<std::string> projectTables(const std::string& project);
    bool open(const std::string& path, std::string* error = nullptr, const std::string& project = {});
    bool openOrCreate(const std::string& project, std::string* error = nullptr);
    void draw(const std::string& language, const std::function<void(const std::string&)>& setLanguage);
    bool isOpen() const { return m_open; }
    bool dirty() const { return m_dirty; }
    bool hasFocus() const { return m_open && m_focused; }
    bool takeSaved() { const bool result = m_saved; m_saved = false; return result; }
    const std::string& message() const { return m_message; }
    const std::string& path() const { return m_path; }
    std::string draftCsv() const;
    bool save();

private:
    void addLanguage();
    void addKey();
    void changed();
    void focusTable();
    Digest::Sha256 m_digest{};
    bool m_new = false, m_saved = false, m_focused = false;
    bool m_scrollToNewKey = false;
    std::string m_summary;
    bool m_recount = true;

    std::string m_path, m_project;
    std::vector<std::vector<std::string>> m_rows;   // [0] = başlık
    bool m_open = false;
    bool m_dirty = false;
    bool m_focus = false;
    bool m_askClose = false;
    char m_filter[64] = {};
    char m_language[16] = {};
    std::string m_message;
    bool m_messageError = false;
};
