#include "Editor/Panels/ProjectManager.h"
#include "Editor/UI/EditorLang.h"
#include "Core/Utf8.h"
#include "Core/FileUtil.h"
#include "Platform/PlatformPaths.h"
#include "Gameplay/ScriptModule.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include "Editor/UI/EditorAnim.h"
#include "Editor/Tools/NativeFileDialog.h"
#include "Editor/Tools/ScriptBuilder.h"
#include "Scene/ProjectSettings.h"
#include "nlohmann/json.hpp"
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>

namespace fs = std::filesystem;

// ════════════════════════════════════════════════════════════════════════════
//  Şablonlar
// ════════════════════════════════════════════════════════════════════════════
namespace ProjectTemplates {

std::vector<Template> list(const fs::path& templatesDir) {
    std::vector<Template> out;
    std::error_code ec;
    if (!fs::is_directory(templatesDir, ec)) return out;
    for (const fs::directory_entry& entry : fs::directory_iterator(templatesDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        Template t;
        t.id = entry.path().filename().string();
        t.dir = entry.path();
        t.name = t.id;
        std::string text;
        if (!FileUtil::readFile(entry.path() / "template.json", text)) continue;
        try {
            const nlohmann::json j = nlohmann::json::parse(text);
            t.name        = j.value("name", t.id);
            t.description = j.value("description", std::string{});
            t.icon        = j.value("icon", std::string{});
            t.order       = j.value("order", 100);
            t.sample      = j.value("sample", false);
            t.kind        = j.value("kind", std::string{});
        } catch (...) {
            continue;
        }
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const Template& a, const Template& b) {
        return a.order != b.order ? a.order < b.order : a.name < b.name;
    });
    return out;
}

std::vector<Template> list() {
    const fs::path data = PlatformPaths::engineDataDirectory();
    return data.empty() ? std::vector<Template>{} : list(data / "templates");
}

std::string validateName(const std::string& name) {
    if (name.empty()) return tr("Bir proje adı yazın.");
    if (name.size() > 80) return tr("Ad en çok 80 karakter olabilir.");
    if (name.find_first_of("/\\:*?\"<>|") != std::string::npos)
        return tr("Ad şu karakterleri içeremez: / \\ : * ? \" < > |");
    if (name.front() == '.' || name.front() == ' ' || name.back() == ' ' || name.back() == '.')
        return tr("Ad nokta ya da boşlukla başlayıp bitemez.");
    return {};
}

bool create(const Template& tpl, const fs::path& parentDir, const std::string& name,
            fs::path& outRoot, std::string& error) {
    error.clear();
    if (const std::string why = validateName(name); !why.empty()) { error = why; return false; }
    std::error_code ec;
    if (!fs::is_directory(tpl.dir, ec)) { error = tr("Şablon bulunamadı: ") + tpl.name; return false; }
    if (parentDir.empty()) { error = tr("Konum seçin."); return false; }
    fs::create_directories(parentDir, ec);
    if (ec || !fs::is_directory(parentDir, ec)) {
        error = tr("Konum oluşturulamadı: ") + parentDir.string();
        return false;
    }
    const fs::path root = parentDir / fs::u8path(name);
    if (fs::exists(root, ec) && !fs::is_empty(root, ec)) {
        error = tr("Bu konumda \"") + name + tr("\" adlı dolu bir klasör zaten var.");
        return false;
    }
    fs::create_directories(root, ec);
    if (ec) { error = tr("Proje klasörü oluşturulamadı: ") + ec.message(); return false; }

    // Şablonun kopyası. Şablonun kendi tanımı ve editör/derleme artıkları girmez.
    auto skip = [](const fs::path& p) {
        const std::string n = p.filename().string();
        return n == "template.json" || n == ".DS_Store" || n == "imgui.ini" ||
               n == ".crowengine" || n == ".editor_play" || n == "Thumbs.db";
    };
    for (auto it = fs::recursive_directory_iterator(tpl.dir, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (skip(it->path())) {
            if (it->is_directory()) it.disable_recursion_pending();
            continue;
        }
        const fs::path rel = it->path().lexically_relative(tpl.dir);
        const fs::path target = root / rel;
        std::error_code itemEc;
        if (it->is_directory(itemEc)) {
            fs::create_directories(target, itemEc);
        } else if (it->is_regular_file(itemEc)) {
            fs::create_directories(target.parent_path(), itemEc);
            fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, itemEc);
        }
        if (itemEc) {
            error = tr("Kopyalanamadı: ") + rel.generic_string() + " (" + itemEc.message() + ")";
            return false;
        }
    }
    if (ec) { error = tr("Şablon okunamadı: ") + ec.message(); return false; }
    // Şablonla gelen hazır derlenmiş script modülü (paketleme üretir): derleyicisi
    // olmayan kullanıcı örnek projeyi yine de oynayabilsin.
    {
        const fs::path prebuilt = tpl.dir / ".crowengine" / "build" / "debug" / ScriptModule::defaultFileName();
        std::error_code pre;
        if (fs::is_regular_file(prebuilt, pre)) {
            const fs::path dst = root / ".crowengine" / "build" / "debug" / ScriptModule::defaultFileName();
            fs::create_directories(dst.parent_path(), pre);
            fs::copy_file(prebuilt, dst, fs::copy_options::overwrite_existing, pre);
            // Motor sürümü ve script listesi modülle birlikte gider: yoksa modül eski sayılır.
            for (const auto& [from, to] : { std::pair(prebuilt.parent_path() / "engine.txt", dst.parent_path() / "engine.txt"),
                                            std::pair(ScriptBuilder::moduleInputsFile(prebuilt),
                                                      ScriptBuilder::moduleInputsFile(dst)) })
                if (fs::is_regular_file(from, pre))
                    fs::copy_file(from, to, fs::copy_options::overwrite_existing, pre);
        }
    }

    ProjectInfo info;
    ProjectSettings::load(root.string(), info);   // şablonun ayarları (başlangıç sahnesi…)
    info.name = name;
    info.formatVersion = ProjectSettings::kFormatVersion;
    info.engineVersion = ProjectSettings::engineVersion();
    info.game.title = name;
    info.game.bundleId = "com.crowengine." + ProjectSettings::slug(name);
    info.game.version = "1.0.0";
    if (!ProjectSettings::save(root.string(), info, &error)) return false;
    outRoot = root;
    return true;
}

fs::path defaultLocation() {
    const fs::path docs = PlatformPaths::documentsDirectory();
    return docs.empty() ? fs::path{} : docs / "CrowEngine Projeleri";
}

} // namespace ProjectTemplates

// ════════════════════════════════════════════════════════════════════════════
//  Son projeler
// ════════════════════════════════════════════════════════════════════════════
namespace {

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

} // namespace

void RecentProjects::load() {
    m_items.clear();
    std::string text;
    if (m_file.empty() || !FileUtil::readFile(m_file, text)) return;
    try {
        const nlohmann::json j = nlohmann::json::parse(text);
        for (const nlohmann::json& item : j.value("projects", nlohmann::json::array())) {
            RecentProject p;
            p.path = item.value("path", std::string{});
            p.name = item.value("name", std::string{});
            p.lastOpened = item.value("lastOpened", 0LL);
            if (!p.path.empty()) m_items.push_back(std::move(p));
        }
    } catch (...) {
        m_items.clear();
    }
    if (m_items.size() > kMax) m_items.resize(kMax);
}

void RecentProjects::save() const {
    if (m_file.empty()) return;
    nlohmann::json list = nlohmann::json::array();
    for (const RecentProject& p : m_items)
        list.push_back({ {"path", p.path}, {"name", p.name}, {"lastOpened", p.lastOpened} });
    std::error_code ec;
    fs::create_directories(m_file.parent_path(), ec);
    FileUtil::writeFileAtomically(m_file, nlohmann::json{ {"projects", list} }.dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

void RecentProjects::touch(const std::string& path, const std::string& name) {
    remove(path);
    m_items.insert(m_items.begin(), RecentProject{ path, name, nowSeconds() });
    if (m_items.size() > kMax) m_items.resize(kMax);
    save();
}

void RecentProjects::remove(const std::string& path) {
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(),
                                 [&](const RecentProject& p) { return p.path == path; }),
                  m_items.end());
    save();
}

// ════════════════════════════════════════════════════════════════════════════
//  Açılış ekranı
// ════════════════════════════════════════════════════════════════════════════
namespace {

using EditorUI::Icon;

std::string displayPath(const std::string& path) {
    const char* home = std::getenv("HOME");
#if defined(_WIN32)
    if (!home) home = std::getenv("USERPROFILE");
#endif
    if (home && home[0]) {
        const std::string h(home);
        if (path.size() >= h.size() && path.compare(0, h.size(), h) == 0)
            return "~" + path.substr(h.size());
    }
    return path;
}

std::string relativeTime(long long then) {
    if (then <= 0) return {};
    const long long d = std::max(0LL, nowSeconds() - then);
    if (d < 60) return tr("az önce");
    if (d < 3600) return std::to_string(d / 60) + tr(" dakika önce");
    if (d < 86400) return std::to_string(d / 3600) + tr(" saat önce");
    if (d < 86400 * 2) return tr("dün");
    if (d < 86400 * 30) return std::to_string(d / 86400) + tr(" gün önce");
    if (d < 86400 * 365) return std::to_string(d / (86400 * 30)) + tr(" ay önce");
    return std::to_string(d / (86400 * 365)) + tr(" yıl önce");
}

// Sığmayan yolu baştan kısaltır: "…/CrowEngine Projeleri/Uzay Macerası"
// (klasör adı yolun en anlamlı kısmıdır).
std::string elideLeft(const std::string& text, float maxWidth) {
    if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth) return text;
    const std::string ellipsis = "…";
    for (size_t i = 1; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) continue;   // UTF-8 devamı
        const std::string candidate = ellipsis + text.substr(i);
        if (ImGui::CalcTextSize(candidate.c_str()).x <= maxWidth) return candidate;
    }
    return ellipsis;
}

Icon templateIcon(const std::string& icon) {
    if (icon == "play") return Icon::Play;
    if (icon == "scene") return Icon::Scene;
    if (icon == "code") return Icon::Code;
    if (icon == "spark") return Icon::Spark;
    if (icon == "plus") return Icon::Plus;
    if (icon == "cube") return Icon::Cube;
    return Icon::Box;
}

// Aksan renkli ana düğme (Oluştur, Aç).
bool AccentButton(const char* label, ImVec2 size, bool enabled = true) {
    const auto& pal = EditorTheme::pal();
    if (!enabled) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, pal.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.accentHi);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.accentLo);
    ImGui::PushStyleColor(ImGuiCol_Text, EditorTheme::onAccent());
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    if (!enabled) ImGui::EndDisabled();
    return clicked;
}

// Konumda boş (kullanılmayan) bir proje adı: "Yeni Oyunum" doluysa
// "Yeni Oyunum 2", "Yeni Oyunum 3"...
std::string freeProjectName(const fs::path& location, const std::string& wanted) {
    std::string base = wanted.empty() ? std::string(tr("Yeni Oyunum")) : wanted;
    // Sondaki sayı ayrılır: "Oyun 3" doluysa "Oyun 4" önerilir, "Oyun 3 2" değil.
    if (const auto space = base.find_last_of(' '); space != std::string::npos && space + 1 < base.size() &&
        base.find_first_not_of("0123456789", space + 1) == std::string::npos)
        base.resize(space);
    auto taken = [&](const std::string& n) {
        std::error_code ec;
        const fs::path p = location / fs::u8path(n);
        return fs::exists(p, ec) && !fs::is_empty(p, ec);
    };
    if (!taken(wanted.empty() ? base : wanted)) return wanted.empty() ? base : wanted;
    for (int i = 2; i < 1000; ++i) {
        const std::string candidate = base + " " + std::to_string(i);
        if (!taken(candidate)) return candidate;
    }
    return base;
}

// Kart zemini: yuvarlak köşeli, ince kenarlıklı.
void CardBackground(ImVec2 mn, ImVec2 mx) {
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(mn, mx, EditorTheme::U32(pal.bg0), EditorTheme::kRadiusLg);
}

} // namespace

void ProjectManagerPanel::init(const fs::path& recentFile) {
    m_recent.setFile(recentFile);
    m_recent.load();
    // Şablonlar templates/ klasöründen okunur (template.json "order" sırasıyla);
    // motor hiçbir şablonu adıyla tanımaz. Varsayılan seçim listenin ilkidir.
    m_templates = ProjectTemplates::list();
    m_template = 0;
    const fs::path location = ProjectTemplates::defaultLocation();
    std::snprintf(m_location, sizeof(m_location), "%s", location.string().c_str());
    // Varsayılan ad konumda doluysa ilk boş numaralı ad (düğme kapalı kalmasın).
    std::snprintf(m_name, sizeof(m_name), "%s", freeProjectName(location, m_name).c_str());
}

void ProjectManagerPanel::openRoot(const std::string& root) {
    if (!onOpen) return;
    std::string error;
    if (onOpen(root, error)) {
        m_message.clear();
    } else {
        setMessage(error.empty() ? tr("Proje açılamadı.") : error, true);
    }
}

void ProjectManagerPanel::openFolder() {
    const fs::path start = m_recent.items().empty()
        ? ProjectTemplates::defaultLocation()
        : fs::u8path(m_recent.items().front().path).parent_path();
    if (auto dir = NativeFileDialog::chooseFolder(tr("Proje klasörünü seç"), start))
        openRoot(dir->string());
}

std::vector<int> ProjectManagerPanel::sampleTemplates() const {
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(m_templates.size()); ++i)
        if (m_templates[static_cast<size_t>(i)].sample) out.push_back(i);
    return out;
}

namespace {
// Şablon adındaki açıklama ("Son Fener (örnek oyun)") proje adına ve örnek listesine girmez.
std::string sampleBaseName(const ProjectTemplates::Template& t) {
    return t.name.substr(0, t.name.find(" ("));
}
}  // namespace

void ProjectManagerPanel::trySample(int index) {
    if (index < 0 || index >= static_cast<int>(m_templates.size())) return;
    const ProjectTemplates::Template& t = m_templates[static_cast<size_t>(index)];
    const fs::path location = m_location[0] ? fs::u8path(m_location) : ProjectTemplates::defaultLocation();
    std::string base = sampleBaseName(t);
    if (base.empty() || !ProjectTemplates::validateName(base).empty()) base = tr("Örnek Oyun");
    const std::string name = freeProjectName(location, base);
    fs::path root;
    std::string error;
    if (ProjectTemplates::create(t, location, name, root, error)) {
        m_samplesOpen = false;
        if (onCreated) onCreated(root.string());
        openRoot(root.string());
    } else {
        setMessage(error, true);
    }
}

void ProjectManagerPanel::draw(bool canClose) {
    // Görsel doğrulama: _FOCUS=pm-new yeni proje adımını, pm-samples örnek listesini açar.
    if (ImGui::GetFrameCount() == 5)
        if (const char* focus = std::getenv("CROWENGINE_EDITOR_FOCUS")) {
            if (std::strcmp(focus, "pm-new") == 0) m_view = View::NewProject;
            if (std::strcmp(focus, "pm-samples") == 0) m_samplesOpen = true;
        }
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, EditorTheme::pal().canvas);
    ImGui::Begin("##ProjectManager", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // İçerik ortada, en çok 1080 px genişlikte.
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = std::min(1080.f, avail.x - 56.f);
    const float left = std::max(28.f, (avail.x - width) * 0.5f);
    const float top = std::max(24.f, std::min(56.f, avail.y * 0.06f));
    ImGui::SetCursorPos(ImVec2(left, top));
    ImGui::BeginGroup();
    drawHeader(width, canClose);
    ImGui::Dummy(ImVec2(0.f, 20.f));
    const float bodyH = std::max(380.f, avail.y - ImGui::GetCursorPosY() - 32.f);
    if (m_view == View::NewProject) {
        drawNewProject(width, bodyH);
    } else {
        const float gap = 20.f;
        const float startW = std::clamp(width * 0.36f, 300.f, 380.f);
        drawStart(startW, bodyH);
        ImGui::SameLine(0.f, gap);
        drawRecent(width - startW - gap, bodyH);
    }
    ImGui::EndGroup();
    ImGui::End();
}

void ProjectManagerPanel::drawHeader(float width, bool canClose) {
    const auto& pal = EditorTheme::pal();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float logo = EditorUI::kBrandMarkSize;
    EditorUI::DrawBrandMark(dl, p, logo);

    ImGui::SetCursorScreenPos(ImVec2(p.x + logo + 16.f, p.y + 1.f));
    ImGui::BeginGroup();
    ImGui::PushFont(EditorUI::StrongFont(), 25.f);
    ImGui::TextUnformatted("CrowEngine");
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::Text(tr("Sürüm %s  ·  2D ve 3D oyun motoru ve editörü"), ProjectSettings::engineVersion());
    ImGui::PopStyleColor();
    ImGui::EndGroup();

    // Sağ üst: güncelleme bildirimi ve editöre dönüş.
    float right = p.x + width;
    if (canClose) {
        const float bw = 150.f;
        ImGui::SetCursorScreenPos(ImVec2(right - bw, p.y + (logo - 34.f) * 0.5f));
        if (ImGui::Button(tr("Editöre dön"), ImVec2(bw, 34.f)) && onClose) onClose();
        right -= bw + 12.f;
    }
    if (!updateText.empty()) {
        const ImVec2 ts = ImGui::CalcTextSize(updateText.c_str());
        const float bw = ts.x + 44.f;
        ImGui::SetCursorScreenPos(ImVec2(right - bw, p.y + (logo - 34.f) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Button, EditorTheme::alpha(pal.accent2, 0.16f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, EditorTheme::alpha(pal.accent2, 0.26f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, EditorTheme::alpha(pal.accent2, 0.34f));
        ImGui::PushStyleColor(ImGuiCol_Text, pal.accent2);
        if (ImGui::Button(updateText.c_str(), ImVec2(bw, 34.f)) && onUpdateClicked)
            onUpdateClicked();
        ImGui::PopStyleColor(4);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + logo));
    ImGui::Dummy(ImVec2(width, 0.f));
}

// ── Başla: üç büyük eylem ─────────────────────────────────────────────────────
void ProjectManagerPanel::drawStart(float width, float height) {
    const auto& pal = EditorTheme::pal();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    CardBackground(origin, ImVec2(origin.x + width, origin.y + height));
    const float pad = 22.f;
    const float inner = width - pad * 2.f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(origin.x + pad, origin.y + pad));
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, 19.f);
    ImGui::TextUnformatted(tr("Başla"));
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::TextUnformatted(tr("Bir proje aç ya da yenisini kur."));
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.f, 12.f));

    // Büyük eylem satırı: renkli simge çemberi, başlık ve kısa açıklama.
    auto action = [&](const char* id, Icon icon, const char* title, const char* hint, bool primary) {
        const ImVec2 size(inner, 64.f);
        const bool clicked = ImGui::InvisibleButton(id, size);
        const bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        const ImVec4 bg = primary ? (hov ? pal.accentHi : pal.accent) : (hov ? pal.bg2 : pal.bg1);
        dl->AddRectFilled(mn, mx, EditorTheme::U32(bg), EditorTheme::kRadiusLg);
        const ImVec4 fg = primary ? EditorTheme::onAccent() : pal.text;
        const ImVec2 ic(mn.x + 32.f, mn.y + size.y * 0.5f);
        EditorUI::DrawIcon(dl, icon, ic, 8.f, EditorTheme::U32(primary ? fg : pal.accent), 1.6f);
        dl->PushClipRect(mn, ImVec2(mx.x - 10.f, mx.y), true);   // dar pencerede yazı karttan taşmaz
        dl->AddText(ImVec2(mn.x + 62.f, mn.y + 13.f), EditorTheme::U32(fg), title);
        dl->AddText(ImVec2(mn.x + 62.f, mn.y + 35.f),
                    EditorTheme::U32(primary ? EditorTheme::alpha(fg, 0.72f) : pal.textDim), hint);
        dl->PopClipRect();
        ImGui::Dummy(ImVec2(0.f, 4.f));
        return clicked;
    };

    if (action("##pm_new", Icon::Plus, tr("Yeni proje"), tr("Şablon seç, ad ver, başla"), true)) {
        m_view = View::NewProject;
        m_focusName = true;
        m_message.clear();
    }
    if (action("##pm_open", Icon::Folder, tr("Proje aç..."), tr("project.json içeren bir klasör"), false))
        openFolder();
    // Örnek oyunlar: düğme altında açılan kısa liste; satıra tıklamak o örneğin
    // kopyasını kurup açar. Tek örnek varsa liste açılmadan doğrudan kurulur.
    const std::vector<int> samples = sampleTemplates();
    if (!samples.empty()) {
        // Kapalıyken alt satır örneklerin türlerini sayar ("2D · 3D · 2.5D"); tek örnek
        // varsa adını yazar. Adların hepsi dar kartın tek satırına sığmaz.
        std::string hint;
        if (samples.size() == 1) hint = sampleBaseName(m_templates[static_cast<size_t>(samples.front())]);
        for (size_t k = 0; samples.size() > 1 && k < samples.size(); ++k) {
            const std::string& kind = m_templates[static_cast<size_t>(samples[k])].kind;
            if (kind.empty()) { hint.clear(); break; }
            if (!hint.empty()) hint += "  \xC2\xB7  ";
            hint += kind;
        }
        if (hint.empty()) hint = tr("Bir örnek seç");
        if (action("##pm_sample", Icon::Play, tr("Örnek oyunu dene"),
                   m_samplesOpen && samples.size() > 1 ? tr("Birini seç") : hint.c_str(), false)) {
            if (samples.size() == 1) trySample(samples.front());
            else m_samplesOpen = !m_samplesOpen;
        }
        const float openT = EditorAnim::toggle(ImGui::GetID("##pm_samples"), m_samplesOpen && samples.size() > 1, 14.f);
        if (openT > 0.001f) {
            const float rowH = 44.f, rowGap = 4.f, indent = 30.f;
            const float fullH = static_cast<float>(samples.size()) * (rowH + rowGap);
            const ImVec2 top = ImGui::GetCursorScreenPos();
            const float shownH = fullH * openT;
            dl->PushClipRect(top, ImVec2(top.x + inner, top.y + shownH), true);
            // Sol kılavuz çizgisi: satırların düğmeye bağlı olduğunu gösterir.
            dl->AddLine(ImVec2(top.x + 32.f, top.y), ImVec2(top.x + 32.f, top.y + fullH - rowGap - rowH * 0.5f),
                        EditorTheme::U32(pal.border), 1.f);
            for (size_t k = 0; k < samples.size(); ++k) {
                const ProjectTemplates::Template& t = m_templates[static_cast<size_t>(samples[k])];
                const ImVec2 mn(top.x + indent + 14.f, top.y + static_cast<float>(k) * (rowH + rowGap));
                const ImVec2 mx(top.x + inner, mn.y + rowH);
                ImGui::SetCursorScreenPos(mn);
                ImGui::PushID(static_cast<int>(k));
                const bool usable = openT > 0.98f;
                const bool clicked = ImGui::InvisibleButton("##pm_sample_row", ImVec2(mx.x - mn.x, rowH)) && usable;
                const bool hov = usable && ImGui::IsItemHovered();
                ImGui::PopID();
                if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                dl->AddLine(ImVec2(top.x + 32.f, mn.y + rowH * 0.5f), ImVec2(mn.x - 4.f, mn.y + rowH * 0.5f),
                            EditorTheme::U32(pal.border), 1.f);
                dl->AddRectFilled(mn, mx, EditorTheme::U32(hov ? pal.bg2 : pal.bg1), EditorTheme::kRadiusLg);
                EditorUI::DrawIcon(dl, templateIcon(t.icon), ImVec2(mn.x + 22.f, mn.y + rowH * 0.5f), 7.f,
                                   EditorTheme::U32(pal.accent), 1.5f);
                const std::string label = sampleBaseName(t);
                const float textY = mn.y + (rowH - ImGui::GetFontSize()) * 0.5f;
                float right = mx.x - 12.f;
                if (!t.kind.empty()) {
                    const float kw = ImGui::CalcTextSize(t.kind.c_str()).x;
                    right -= kw;
                    dl->AddText(ImVec2(right, textY), EditorTheme::U32(pal.textDim), t.kind.c_str());
                    right -= 10.f;
                }
                dl->PushClipRect(mn, ImVec2(right, mx.y), true);
                dl->AddText(ImVec2(mn.x + 44.f, textY), EditorTheme::U32(pal.text), label.c_str());
                dl->PopClipRect();
                if (clicked) trySample(samples[k]);
            }
            dl->PopClipRect();
            ImGui::SetCursorScreenPos(top);
            ImGui::Dummy(ImVec2(inner, shownH));
        }
    }

    // Alt kısım: projelerin nerede durduğu (kullanıcının klasörü, motorun değil).
    const float noteY = origin.y + height - pad - ImGui::GetTextLineHeightWithSpacing() * 3.f;
    if (ImGui::GetCursorScreenPos().y < noteY) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + pad, noteY));
        ImGui::PushTextWrapPos(origin.x + pad + inner);
        ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
        ImGui::TextWrapped(tr("Projeler %s altında durur. Motoru silmek ya da güncellemek "
                           "projelerine dokunmaz."), displayPath(ProjectTemplates::defaultLocation().string()).c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
    }
    ImGui::EndGroup();
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, height));
}

// ── Yeni proje: şablon kartları, ad ve konum ─────────────────────────────────
void ProjectManagerPanel::drawNewProject(float width, float height) {
    const auto& pal = EditorTheme::pal();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    CardBackground(origin, ImVec2(origin.x + width, origin.y + height));
    const float pad = 26.f;
    const float inner = width - pad * 2.f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(origin.x + pad, origin.y + pad));
    ImGui::BeginGroup();
    if (EditorUI::ToolButton("##pm_back", Icon::Back, false, true, tr("Geri  (Esc)"), ImVec2(32.f, 30.f)) ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive())) {
        m_view = View::Home;
        m_message.clear();
    }
    ImGui::SameLine(0.f, 10.f);
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, 19.f);
    ImGui::TextUnformatted(tr("Yeni proje"));
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::TextUnformatted(tr("Bir şablon seç; her şeyi sonra değiştirebilirsin."));
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0.f, 12.f));

    // Şablon kartları: iki sütun.
    bool doubleClicked = false;
    if (m_templates.empty())
        ImGui::TextColored(ImVec4(0.96f, 0.42f, 0.38f, 1.f), tr("Şablon bulunamadı: motor verisi eksik (templates/)."));
    const float gap = 14.f;
    const float cardW = (inner - gap) * 0.5f;
    float rowH = 0.f;
    for (int i = 0; i < static_cast<int>(m_templates.size()); ++i) {
        const ProjectTemplates::Template& t = m_templates[static_cast<size_t>(i)];
        const float descH = ImGui::CalcTextSize(t.description.c_str(), nullptr, false, cardW - 90.f).y;
        rowH = std::max(rowH, std::max(92.f, 44.f + descH + 16.f));
    }
    for (int i = 0; i < static_cast<int>(m_templates.size()); ++i) {
        const ProjectTemplates::Template& t = m_templates[static_cast<size_t>(i)];
        if (i % 2) ImGui::SameLine(0.f, gap);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tpl", ImVec2(cardW, rowH))) m_template = i;
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_template = i;
            doubleClicked = true;
        }
        const bool sel = m_template == i;
        const bool hov = ImGui::IsItemHovered();
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        dl->AddRectFilled(mn, mx, EditorTheme::U32(sel ? pal.bg2 : (hov ? pal.bg2 : pal.bg1)), EditorTheme::kRadiusLg);
        if (sel) dl->AddRect(mn, mx, EditorTheme::U32(pal.light ? pal.accentLo : pal.accent), EditorTheme::kRadiusLg, 0, 1.5f);
        const ImVec2 ic(mn.x + 38.f, mn.y + 38.f);
        EditorUI::DrawIcon(dl, templateIcon(t.icon), ic, 10.f,
                           EditorTheme::U32(sel ? pal.accent : EditorTheme::mix(pal.textDim, pal.accent, 0.5f)), 1.5f);
        dl->AddText(ImVec2(mn.x + 74.f, mn.y + 16.f), EditorTheme::U32(pal.text), t.name.c_str());
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(mn.x + 74.f, mn.y + 40.f),
                    EditorTheme::U32(pal.textDim), t.description.c_str(), nullptr, cardW - 90.f);
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0.f, 14.f));

    // Ad ve konum yan yana. İkinci sütun ilk sütunun üst kenarından başlar: SameLine
    // ilk grubun metin tabanını taşır ve "Konum" etiketi aşağı kayardı.
    const float half = (inner - gap) * 0.5f;
    const ImVec2 fieldsTop = ImGui::GetCursorScreenPos();
    ImGui::BeginGroup();
    ImGui::TextUnformatted(tr("Proje adı"));
    ImGui::SetNextItemWidth(half);
    if (m_focusName) { ImGui::SetKeyboardFocusHere(); m_focusName = false; }
    const bool enter = ImGui::InputText("##pm_name", m_name, sizeof(m_name),
                                        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(fieldsTop.x + half + gap, fieldsTop.y));
    ImGui::BeginGroup();
    ImGui::TextUnformatted(tr("Konum"));
    const float browseW = 90.f;
    ImGui::SetNextItemWidth(half - browseW - 8.f);
    ImGui::InputText("##pm_loc", m_location, sizeof(m_location));
    ImGui::SameLine(0.f, 8.f);
    if (ImGui::Button(tr("Seç..."), ImVec2(browseW, 0.f))) {
        if (auto dir = NativeFileDialog::chooseFolder(tr("Projelerin konumu"), fs::u8path(m_location)))
            std::snprintf(m_location, sizeof(m_location), "%s", dir->string().c_str());
    }
    ImGui::EndGroup();

    const std::string name = m_name;
    const std::string why = ProjectTemplates::validateName(name);
    const fs::path target = fs::u8path(m_location) / fs::u8path(name.empty() ? "?" : name);
    std::error_code ec;
    const bool exists = why.empty() && fs::exists(target, ec) && !fs::is_empty(target, ec);
    ImGui::Dummy(ImVec2(0.f, 4.f));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner);
    if (!why.empty()) {
        ImGui::TextColored(ImVec4(0.96f, 0.42f, 0.38f, 1.f), "%s", why.c_str());
    } else if (exists) {
        ImGui::TextColored(ImVec4(0.98f, 0.80f, 0.30f, 1.f), tr("Bu konumda aynı adlı dolu bir klasör var."));
        const std::string suggestion = freeProjectName(fs::u8path(m_location), name);
        if (suggestion != name) {
            ImGui::SameLine();
            char label[160];
            std::snprintf(label, sizeof(label), tr("\"%s\" adını kullan"), suggestion.c_str());
            if (ImGui::SmallButton(label))
                std::snprintf(m_name, sizeof(m_name), "%s", suggestion.c_str());
        }
    } else {
        ImGui::TextDisabled(tr("Oluşturulacak klasör: %s"), displayPath(target.string()).c_str());
    }
    ImGui::PopTextWrapPos();
    if (!m_message.empty()) ImGui::TextColored(ImVec4(0.96f, 0.42f, 0.38f, 1.f), "%s", m_message.c_str());

    // Düğmeler kartın dibinde, sağda.
    const float bh = 40.f, createW = 200.f, cancelW = 110.f;
    const float bottom = origin.y + height - pad - bh;
    ImGui::SetCursorScreenPos(ImVec2(origin.x + width - pad - createW - 10.f - cancelW,
                                     std::max(bottom, ImGui::GetCursorScreenPos().y + 8.f)));
    if (ImGui::Button(tr("Vazgeç"), ImVec2(cancelW, bh))) {
        m_view = View::Home;
        m_message.clear();
    }
    ImGui::SameLine(0.f, 10.f);
    const bool canCreate = why.empty() && !exists && !m_templates.empty() && m_location[0];
    if ((AccentButton(tr("Projeyi oluştur"), ImVec2(createW, bh), canCreate) ||
         ((enter || doubleClicked) && canCreate))) {
        fs::path root;
        std::string error;
        if (ProjectTemplates::create(m_templates[static_cast<size_t>(m_template)],
                                     fs::u8path(m_location), name, root, error)) {
            // Bir sonraki yeni proje için ad hazır (aynı ad artık dolu).
            std::snprintf(m_name, sizeof(m_name), "%s",
                          freeProjectName(fs::u8path(m_location), name).c_str());
            m_view = View::Home;
            if (onCreated) onCreated(root.string());
            openRoot(root.string());
        } else {
            setMessage(error, true);
        }
    }
    ImGui::EndGroup();
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, height));
}

// ── Son projeler: aranabilir liste ───────────────────────────────────────────
void ProjectManagerPanel::drawRecent(float width, float height) {
    const auto& pal = EditorTheme::pal();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    CardBackground(origin, ImVec2(origin.x + width, origin.y + height));
    const float pad = 22.f;
    const float inner = width - pad * 2.f;
    const auto& items = m_recent.items();

    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(origin.x + pad, origin.y + pad));
    ImGui::BeginGroup();
    const ImVec2 titlePos = ImGui::GetCursorScreenPos();
    ImGui::PushFont(nullptr, 19.f);
    ImGui::TextUnformatted(tr("Son projeler"));
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text, pal.textDim);
    ImGui::TextUnformatted(tr("Açmak için tıkla. Listeden kaldırmak dosyalara dokunmaz."));
    ImGui::PopStyleColor();

    // Sağ üstte arama (liste uzadıkça işe yarar).
    if (items.size() > 4) {
        const float fw = std::min(220.f, inner * 0.4f);
        const ImVec2 back = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(origin.x + width - pad - fw, titlePos.y + 2.f));
        ImGui::SetNextItemWidth(fw);
        ImGui::InputTextWithHint("##pm_filter", tr("Proje ara..."), m_filter, sizeof(m_filter));
        ImGui::SetCursorScreenPos(back);
    }
    ImGui::Dummy(ImVec2(0.f, 10.f));

    if (!m_message.empty() && m_view == View::Home) {
        const ImVec4 col = m_messageError ? ImVec4(0.96f, 0.42f, 0.38f, 1.f) : pal.accent;
        const ImVec2 mn = ImGui::GetCursorScreenPos();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + inner - 24.f);
        const ImVec2 ts = ImGui::CalcTextSize(m_message.c_str(), nullptr, false, inner - 24.f);
        ImGui::GetWindowDrawList()->AddRectFilled(
            mn, ImVec2(mn.x + inner, mn.y + ts.y + 18.f),
            EditorTheme::U32(EditorTheme::alpha(col, 0.12f)), 10.f);
        ImGui::SetCursorScreenPos(ImVec2(mn.x + 12.f, mn.y + 9.f));
        ImGui::TextColored(col, "%s", m_message.c_str());
        ImGui::PopTextWrapPos();
        ImGui::SetCursorScreenPos(ImVec2(mn.x, mn.y + ts.y + 26.f));
    }

    const float listH = origin.y + height - pad - ImGui::GetCursorScreenPos().y;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::BeginChild("##pm_recent", ImVec2(inner, std::max(80.f, listH)), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleColor();
    if (items.empty()) {
        // Boş liste: ne yapılacağını söyleyen sakin bir karşılama.
        ImGui::Dummy(ImVec2(0.f, 40.f));
        // Aynı işaret, temanın sakin renkleriyle (şekil başlıktakiyle aynı).
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float logo = EditorUI::kBrandMarkSize;
        const ImVec2 top = ImGui::GetCursorScreenPos();
        EditorUI::DrawBrandMark(dl, ImVec2(top.x + (inner - logo) * 0.5f, top.y), logo,
                                EditorTheme::U32(pal.bg2), EditorTheme::U32(pal.textDim));
        ImGui::Dummy(ImVec2(0.f, logo + 14.f));
        const char* text = tr("Henüz proje yok.");
        const char* sub = tr("Soldan yeni bir proje kur ya da bir örnek oyunu dene.");
        ImGui::SetCursorPosX(std::max(0.f, (inner - ImGui::CalcTextSize(text).x) * 0.5f));
        ImGui::TextUnformatted(text);
        ImGui::SetCursorPosX(std::max(0.f, (inner - ImGui::CalcTextSize(sub).x) * 0.5f));
        ImGui::TextDisabled("%s", sub);
    }
    std::string removePath, openPath;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::string filter = m_filter;
    auto matches = [&filter](const std::string& text) {
        if (filter.empty()) return true;
        return Utf8::containsLoose(text, filter);
    };
    int shown = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        const RecentProject& p = items[i];
        const std::string title = p.name.empty() ? fs::u8path(p.path).filename().string() : p.name;
        if (!matches(title) && !matches(p.path)) continue;
        ++shown;
        ImGui::PushID(static_cast<int>(i));
        const bool missing = !ProjectSettings::isProject(p.path);
        const float rowH = 62.f;
        const ImVec2 mn = ImGui::GetCursorScreenPos();
        const ImVec2 mx(mn.x + inner, mn.y + rowH);
        const float removeW = 30.f;
        if (ImGui::InvisibleButton("##row", ImVec2(inner - removeW - 12.f, rowH)) && !missing)
            openPath = p.path;
        const bool hov = ImGui::IsItemHovered();
        ImGui::SameLine(0.f, 0.f);
        ImGui::SetCursorScreenPos(ImVec2(mx.x - removeW - 14.f, mn.y + (rowH - removeW) * 0.5f));
        const bool removeClicked = ImGui::InvisibleButton("##rm", ImVec2(removeW, removeW));
        const bool rmHov = ImGui::IsItemHovered();
        if (rmHov) ImGui::SetTooltip(tr("Listeden kaldır (dosyalar silinmez)"));
        if (removeClicked) removePath = p.path;
        const bool rowHot = hov || rmHov;

        if (rowHot) dl->AddRectFilled(mn, mx, EditorTheme::U32(pal.bg2), EditorTheme::kRadiusLg);
        const ImVec2 ic(mn.x + 28.f, mn.y + rowH * 0.5f);
        dl->AddRectFilled(ImVec2(ic.x - 18.f, ic.y - 18.f), ImVec2(ic.x + 18.f, ic.y + 18.f),
                          EditorTheme::U32(missing ? pal.bg2 : EditorTheme::alpha(pal.accent, 0.16f)), 9.f);
        EditorUI::DrawIcon(dl, Icon::Folder, ic, 8.f,
                           EditorTheme::U32(missing ? pal.textDim : pal.accent), 1.8f);
        dl->AddText(ImVec2(mn.x + 58.f, mn.y + 11.f),
                    EditorTheme::U32(missing ? pal.textDim : pal.text), title.c_str());
        const float subW = inner - 58.f - removeW - 30.f;
        std::string sub = elideLeft(displayPath(p.path), subW - (missing ? 90.f : 0.f));
        if (missing) sub = tr("Bulunamadı · ") + sub;
        dl->AddText(ImVec2(mn.x + 58.f, mn.y + 33.f), EditorTheme::U32(pal.textDim), sub.c_str());
        const std::string when = relativeTime(p.lastOpened);
        const ImVec2 ws = ImGui::CalcTextSize(when.c_str());
        dl->AddText(ImVec2(mx.x - removeW - 26.f - ws.x, mn.y + 11.f),
                    EditorTheme::U32(pal.textDim), when.c_str());
        if (rowHot) {
            const ImVec2 rc(mx.x - removeW * 0.5f - 14.f, mn.y + rowH * 0.5f);
            if (rmHov) dl->AddCircleFilled(rc, 14.f, EditorTheme::U32(pal.bg3));
            const float r = 5.f;
            const ImU32 xc = EditorTheme::U32(rmHov ? pal.text : pal.textDim);
            dl->AddLine(ImVec2(rc.x - r, rc.y - r), ImVec2(rc.x + r, rc.y + r), xc, 1.6f);
            dl->AddLine(ImVec2(rc.x - r, rc.y + r), ImVec2(rc.x + r, rc.y - r), xc, 1.6f);
        }
        if (hov && !missing) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetCursorScreenPos(ImVec2(mn.x, mx.y));
        ImGui::Dummy(ImVec2(inner, 4.f));
        ImGui::PopID();
    }
    if (!items.empty() && shown == 0) ImGui::TextDisabled(tr("\"%s\" ile eşleşen proje yok."), m_filter);
    ImGui::EndChild();
    ImGui::EndGroup();
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, height));

    if (!removePath.empty()) m_recent.remove(removePath);
    if (!openPath.empty()) openRoot(openPath);
}
