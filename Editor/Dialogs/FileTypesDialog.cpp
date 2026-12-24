#include "Editor/App/EditorApp.h"
#include "Editor/Content/FileGuide.h"
#include "Editor/UI/EditorLang.h"
#include "Editor/UI/EditorTheme.h"
#include "Editor/UI/EditorWidgets.h"
#include <imgui.h>
#include <algorithm>

namespace {
void drawFormats(char* filter, std::size_t size, float footer) {
    const auto& pal = EditorTheme::pal();
    ImGui::TextWrapped("%s", tr("Proje panelinde çift tıklayın veya Hızlı Aç komutunu kullanın. Kod editörü UTF-8 metinleri açar. Dosya sınırı 4 MiB, satır sınırı 1 MiB."));
    ImGui::Spacing();
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1.f);
    ImGui::InputTextWithHint("##type_filter", tr("Uzantı veya kullanım ara    .cpp, .csv, 3D, shader…"), filter, size);
    ImGui::Spacing();
    const auto needle = TextSearch::searchKey(filter);
    using Kind = AssetTypes::Kind;
    if (!ImGui::BeginTable("##file_types", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp,
                           ImVec2(0, -footer))) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("Tür ve uzantı"), ImGuiTableColumnFlags_WidthStretch, 0.27f);
    ImGui::TableSetupColumn(tr("Düzenleme ve kullanım"), ImGuiTableColumnFlags_WidthStretch, 0.57f);
    ImGui::TableSetupColumn(tr("Paket"), ImGuiTableColumnFlags_WidthStretch, 0.16f);
    ImGui::TableHeadersRow();
    int count = 0;
    for (const auto& type : AssetTypes::formats) {
        const char* name = FileGuide::title(type.kind);
        const char* usage = FileGuide::usage(type.kind);
        const char* packed = type.kind == Kind::Source ? tr("Derlenir") : type.packaged ? tr("Dahil") : tr("Hariç");
        if (!needle.empty() && TextSearch::searchKey(std::string(name) + " " + type.extensions + " " +
                                                      usage + " " + packed).find(needle) == std::string::npos) continue;
        ++count;
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextColored(pal.accent2, "%s", name);
        ImGui::TextDisabled("%s", type.extensions);
        ImGui::PopTextWrapPos();
        ImGui::TableSetColumnIndex(1);
        ImGui::TextWrapped("%s", usage);
        ImGui::TableSetColumnIndex(2);
        ImGui::TextWrapped("%s", packed);
    }
    if (!count) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(1);
        ImGui::TextWrapped("%s", FileGuide::unsupportedFormat(needle));
    }
    ImGui::EndTable();
}

void section(const char* title, const char* text) {
    ImGui::Spacing();
    ImGui::TextColored(EditorTheme::pal().accent2, "%s", title);
    ImGui::TextWrapped("%s", text);
    ImGui::Spacing();
}
} // namespace

void EditorApp::drawFileTypesPopup() {
    const char* title = tr("Kullanım rehberi");
    if (m_openFileTypes) {
        m_typeFilter[0] = '\0';
        ImGui::OpenPopup(title);
        m_openFileTypes = false;
    }
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(880.f, viewport->WorkSize.x - 32.f),
                                    std::min(680.f, viewport->WorkSize.y - 32.f)), ImGuiCond_Always);
    bool open = true;
    if (!ImGui::BeginPopupModal(title, &open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize))
        return;
    const char* pages[] = {tr("Dosya türleri"), tr("Sahne ve oyun"), tr("Kod editörü"), tr("Yerelleştirme"), tr("Yayın")};
    const int page = EditorUI::Segmented("##guide_pages", pages, IM_ARRAYSIZE(pages), m_guidePage);
    if (page >= 0) m_guidePage = page;
    ImGui::Spacing();
    const float footer = ImGui::GetFrameHeightWithSpacing() * 1.6f;
    if (m_guidePage == 0) {
        drawFormats(m_typeFilter, sizeof(m_typeFilter), footer);
    } else {
        const char* command = nullptr;
        auto link = [&](const char* id, const char* label) {
            ImGui::BeginDisabled(!m_actions.enabled(id));
            if (ImGui::Button(label)) command = id;
            ImGui::EndDisabled();
        };
        ImGui::PushID(m_guidePage);
        if (ImGui::BeginChild("##guide_body", ImVec2(0, -footer))) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.f, 7.f));
            if (m_guidePage == 1) {
                section(tr("1   Bir sahne açın"),
                        tr("Proje panelinde bir sahneye çift tıklayın. Hiyerarşi’den nesne seçin. Inspector’da bileşen ekleyin ve değerlerini düzenleyin. Sahne görünümünde taşıma, döndürme ve ölçekleme araçlarını kullanın."));
                section(tr("2   Görüntü ve fizik"),
                        tr("Dosya > Sahne ayarları ile yerçekimini, müziği ve ışığı düzenleyin. 2D fizik Box2D, 3D fizik Jolt kullanır. 3D ortam bölümünde gölgeleri, yansımaları ve kenar yumuşatmayı ayarlayın."));
                section(tr("3   Oyunu deneyin"),
                        tr("Oynat ile sahnenin bir kopyasını çalıştırın. Duraklat ile durun, Tek kare ile ilerleyin. Durdurduğunuzda düzenleme sahnesine dönersiniz. Oyun kayıtları ayrı saklanır."));
                section(tr("4   Çizimi inceleyin"),
                        tr("Görünüm > Profiler ile kare süresini ve çizim çağrılarını izleyin. Işın izli gölgeler ve yansımalar uyumlu Metal aygıtlarında çalışır. Diğer aygıtlarda gölge haritaları ve ekran uzayı yansımaları kullanılır."));
                link("scene.settings", tr("Sahne ayarları"));
                ImGui::SameLine();
                link("view.profiler", tr("Profiler"));
            } else if (m_guidePage == 2) {
                section(tr("1   C++17 ile oyun kodu"),
                        tr("Proje panelindeki + menüsünden Oyun scripti (C++) seçin. Editör kaynağı Scripts/ altında oluşturur. Inspector’da nesneye Script bileşeni ekleyip kayıtlı script adını seçin."));
                section(tr("2   Düzenleme"),
                        tr("Ctrl+Boşluk ile önerileri açın. Ok tuşlarıyla seçip Tab veya Enter ile ekleyin. Ctrl/⌘+F bul ve değiştir, Ctrl/⌘+G satıra git, F3 sonraki eşleşme. Öneriler motor API’sinden ve proje içeriğinden gelir."));
                section(tr("3   Derleme ve hata ayıklama"),
                        tr("Güvenilir projelerde Clang (macOS) veya MSVC (Windows) yazarken C++ kaynağını denetler. F8 ve Shift+F8 hatalar arasında geçer. Kaydedince motor script modülünü derler ve başarıyla derlenen kodu yükler. Çıktıyı Konsol’da izleyin."));
                section(tr("4   Materyaller"),
                        tr("Proje panelindeki + menüsünden Shader seçin. .shader dosyası kaydedildiğinde glslang ve SPIRV-Cross ile grafik arka ucuna uyarlanır. Materyali Inspector’dan seçin."));
                link("workspace.code", tr("Kod çalışma alanı"));
                ImGui::SameLine();
                link("view.console", tr("Konsolu aç"));
            } else if (m_guidePage == 3) {
                section(tr("1   Çeviri tablosunu açın"),
                        tr("Dosya > Çeviri tablosu ile başlayın. İlk kayıt proje kökünde translations.csv oluşturur. Tabloları translations/ altında da tutabilirsiniz. Proje panelinde bir CSV’ye çift tıklayarak ilgili tabloyu açın."));
                section(tr("2   Bir anahtar ve dillerini yazın"),
                        tr("Örnek MENU_START satırını kullanın veya + Anahtar ile yeni satır ekleyin. tr için Başla, en için Start yazın. Almanca için “de” yazıp + Dil’e basın. Boş çeviriler renkle gösterilir. Tabloyu kaydedin."));
                section(tr("3   Sahneye bağlayın"),
                        tr("Bir Metin bileşeninin Yazı alanına MENU_START girin. Inspector’da etkin karşılığı görün. C++ script’inde tr(\"MENU_START\") aynı metni döndürür. Anahtar bulunamazsa yazı olduğu gibi görünür."));
                section(tr("4   Oyun dilini değiştirin"),
                        tr("Tablodaki Oyun dili listesinden veya Oynat yanındaki oktan bir dil seçin. Seçim project.json içine kaydedilir. Otomatik seçim sistem dilini izler. Editör arayüzünün dili dişli menüsünden ayrı ayarlanır."));
                link("project.translations", tr("Çeviri tablosunu aç"));
            } else {
                section(tr("1   Oyun ayarları"),
                        tr("Dosya > Ayarlar ile projenizi yapılandırın. Başlangıç sahnesini, pencere boyutunu ve simgeyi dışa aktarma penceresinde kontrol edin. Aktarım açık belgeleri kaydeder. Önce olası çakışmaları çözün."));
                section(tr("2   Standart"),
                        tr("Kurulu Windows veya macOS şablonunu seçin. Oyunu ve isterseniz paylaşım ZIP’ini oluşturun. C++ kodu diğer sistemde derlendiyse o platformun güncel modülü kullanılabilir."));
                section(tr("3   Mühürlü yayın"),
                        tr("Bu bilgisayarın platformu için oyuncu ve oyun kodu birlikte bağlanır. Oyuncu açılışta game.pak bütünlüğünü denetler. Python 3, CMake ve C++ araçları gerekir. İçerik doğrulaması dosyaları şifrelemez."));
                section(tr("4   SteamPipe"),
                        tr("AppID ve DepotID ile yerel oyun klasörü ve VDF dosyaları hazırlanır. Steamworks SDK yalnızca Steam API entegrasyonu için gerekir. Önizleme varsayılan olarak açıktır. Editör Steam’e bağlanmaz veya yükleme yapmaz."));
                link("game.export", tr("Oyunu dışa aktar..."));
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
        ImGui::PopID();
        if (command) {
            ImGui::CloseCurrentPopup();
            m_actions.run(command);
        }
    }
    ImGui::Spacing();
    const float buttonWidth = 110.f;
    const float edge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::PushTextWrapPos(edge - buttonWidth - 12.f);
    ImGui::TextDisabled("%s", m_guidePage != 0 ? tr("Kısayolları Yardım menüsünden inceleyebilir ve değiştirebilirsiniz.") : tr("Paket sütunu oyun varlıkları içindir. Gizli dosyalar, derleme ve dışa aktarma klasörleri atlanır."));
    ImGui::PopTextWrapPos();
    ImGui::SameLine(edge - buttonWidth);
    if (ImGui::Button(tr("Kapat"), ImVec2(buttonWidth, 0.f)) || !open || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
