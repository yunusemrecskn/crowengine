#include "Editor/App/EditorApp.h"
#include "Editor/Content/EditableText.h"
#include "Editor/Content/AssetTypes.h"
#include "Editor/Content/EntityTemplates.h"
#include "Editor/Content/FileGuide.h"
#include "Scene/ProjectSettings.h"
#include "Scene/SceneSerializer.h"
#include "Systems/Animation3D.h"
#include "Renderer3D/MeshLibrary.h"
#include "Core/FileUtil.h"
#include "TestHarness.h"
#include "Platform/Process.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <functional>
#include <iostream>
#include <limits>

// Drive the production modal code in a headless ImGui context.
// Explicit template instantiation keeps test access out of the editor API.
#define ACCESS(T, tag, member) \
    struct tag { friend auto access(tag); }; \
    template<auto M> struct tag##Access { friend auto access(tag) { return M; } }; \
    template struct tag##Access<&T::member>;
ACCESS(EditorApp, Root, m_projectRoot)
ACCESS(EditorApp, HasProject, m_hasProject)
ACCESS(EditorApp, Path, m_scenePath)
ACCESS(EditorApp, SceneData, m_editScene)
ACCESS(EditorApp, History, m_history)
ACCESS(EditorApp, Dirty, m_dirty)
ACCESS(EditorApp, Tabs, m_tabs)
ACCESS(EditorApp, Active, m_activeTab)
ACCESS(EditorApp, LastAutosave, m_lastAutosave)
ACCESS(EditorApp, OpenTab, openSceneTab)
ACCESS(EditorApp, EnsureTabs, ensureSceneTabs)
ACCESS(EditorApp, LoadDocument, openScene)
ACCESS(EditorApp, LoadBlank, loadBlankScene)
ACCESS(EditorApp, EmptyProject, openEmptyProject)
ACCESS(EditorApp, CreateScene, createScene)
ACCESS(EditorApp, NewScenePrompt, m_openNewScenePopup)
ACCESS(EditorApp, RecoveryPrompt, m_openRecoverPopup)
ACCESS(EditorApp, AfterMove, afterAssetMove)
ACCESS(EditorApp, AssetsPanel, m_assets)
ACCESS(EditorApp, FilesDropped, m_droppedFiles)
ACCESS(EditorApp, OnViewport, m_dropOnViewport)
ACCESS(EditorApp, DropPoint, m_dropPoint)
ACCESS(EditorApp, ImportDrop, processDroppedFiles)
ACCESS(EditorApp, DropAt, dropOnScene)
ACCESS(EditorApp, SelectionId, m_selected)
ACCESS(EditorApp, EditedScene, sceneTextSaved)
ACCESS(EditorApp, EditedPrompt, m_openSceneChangedPopup)
ACCESS(EditorApp, PlayingFlag, m_playing)
ACCESS(EditorApp, RefreshSceneText, refreshEditedScene)
ACCESS(EditorApp, SlicePanel, m_slicer)
ACCESS(SpriteSlicerPanel, ApplySlice, apply)
ACCESS(SpriteSlicerPanel, SliceGrid, m_grid)
ACCESS(SpriteSlicerPanel, SliceClips, m_clips)
ACCESS(EditorApp, SceneView3D, m_view3D)
ACCESS(EditorApp, SceneCamera3D, m_cam3D)
ACCESS(EditorApp, FramePending, m_frameCameraPending)
ACCESS(EditorApp, SceneZoom, m_zoom)
ACCESS(EditorApp, ScenePosition, m_camPos)
ACCESS(EditorApp, SceneDrag3D, m_drag3D)
ACCESS(EditorApp, Input3D, viewport3DInput)
ACCESS(EditorApp, GizmoView, gizmoView3D)
ACCESS(EditorApp, ViewHovered, m_viewportHovered)
ACCESS(EditorApp, LeftPress, m_leftPressInView)
ACCESS(EditorApp, SnapOn, m_snap)
ACCESS(EditorApp, SnapMove3D, m_snapMove3D)
ACCESS(EditorApp, PushHistory, pushHistory)
ACCESS(EditorApp, RecoveryWrite, writeRecoveryCopies)
ACCESS(EditorApp, RecoverPath, m_recoverPath)
ACCESS(EditorApp, MarkDirty, markDirty)
ACCESS(EditorApp, RequestClose, requestCloseSceneTab)
ACCESS(EditorApp, DrawClose, drawCloseTabPopup)
ACCESS(EditorApp, Autosave, autosaveTick)
ACCESS(EditorApp, AutosavePath, autosavePath)
ACCESS(EditorApp, Save, saveScene)
ACCESS(EditorApp, OpenSaveAs, m_openSaveAsPopup)
ACCESS(EditorApp, DrawSaveAs, drawSaveAsPopup)
ACCESS(EditorApp, SaveAsName, m_saveAsName)
ACCESS(EditorApp, SaveAsOverwrite, m_saveAsOverwrite)
ACCESS(EditorApp, SaveAll, saveAllScenes)
ACCESS(EditorApp, RequestQuit, requestQuit)
ACCESS(EditorApp, DrawQuit, drawQuitConfirmPopup)
ACCESS(EditorApp, QuitRequested, m_quitRequested)
ACCESS(EditorApp, CheckAutosave, checkAutosave)
ACCESS(EditorApp, DrawRecovery, drawRecoverPopup)
ACCESS(EditorApp, RecoverUnreadable, recoverUnreadableScene)
ACCESS(EditorApp, ConfirmClear, m_confirmClearSaves)
ACCESS(EditorApp, DrawClear, drawClearSavesPopup)
ACCESS(AssetPanel, NewKind, m_newFileKind)
ACCESS(AssetPanel, NewName, m_newFileName)
ACCESS(AssetPanel, CreateFileInPanel, createPendingFile)
ACCESS(EditorApp, Status, m_status)
ACCESS(EditorApp, Code, m_code)
ACCESS(EditorApp, ShowCode, m_showCode)
ACCESS(EditorApp, Table, m_translationTable)
ACCESS(EditorApp, Actions, m_actions)
ACCESS(EditorApp, BindActions, setupActions)
ACCESS(EditorApp, RefreshTables, refreshTranslations)
ACCESS(EditorApp, SetLanguage, setGameLanguage)
ACCESS(EditorApp, SaveDocuments, saveAllDocuments)
ACCESS(EditorApp, StartExport, startExport)
ACCESS(EditorApp, ShowExport, m_openExportPopup)
ACCESS(EditorApp, DrawExport, drawExportPopup)
ACCESS(EditorApp, ExportName, m_expName)
ACCESS(EditorApp, ExportScene, m_expScene)
ACCESS(EditorApp, ExportDir, m_expDir)
ACCESS(EditorApp, ExportSettings, m_expPublish)
ACCESS(EditorApp, ExportJob, m_exportJob)
ACCESS(EditorApp, Restricted, m_restricted)
ACCESS(Application, Running, m_running)
ACCESS(Application, MeasureFrame, measureFrame)
ACCESS(CodeEditorPanel, CodeDocs, m_docs)
ACCESS(CodeEditorPanel, DiagnosticJump, jumpToDiagnostic)
ACCESS(CodeEditorPanel, CodeFocus, m_focused)
ACCESS(CodeEditorPanel, CodeCheckable, checkable)
ACCESS(CodeEditorPanel, ReplaceFound, replaceFound)
ACCESS(CodeEditorPanel, Replacement, m_replaceText)
ACCESS(TranslationTablePanel, TableRows, m_rows)
ACCESS(TranslationTablePanel, TableChanged, changed)
ACCESS(TranslationTablePanel, TableNewKey, addKey)
ACCESS(TranslationTablePanel, TableNewLang, addLanguage)
ACCESS(TranslationTablePanel, TableLangCode, m_language)
#undef ACCESS

template<class Tag> decltype(auto) field(EditorApp& app, Tag tag) { return app.*access(tag); }
template<class Tag, class... Args> decltype(auto) invoke(EditorApp& app, Tag tag, Args&&... args) {
    return (app.*access(tag))(std::forward<Args>(args)...);
}
namespace fs = std::filesystem;

template<class T> void frame(T& app, void (T::*draw)(), ImGuiID activate = 0, ImGuiWindow* window = nullptr) {
    ImGui::NewFrame();
    if (activate) {
        auto& g = *GImGui;
        g.NavWindow = window;
        g.NavInputSource = ImGuiInputSource_Keyboard;
        g.NavActivateId = g.NavActivateDownId = g.NavActivatePressedId = activate;
    }
    (app.*draw)();
    ImGui::Render();
}
template<class Tag> void draw(EditorApp& app, Tag tag) { frame(app, access(tag)); }
template<class Tag> void button(EditorApp& app, Tag tag, const char* title, const char* text) {
    draw(app, tag);
    draw(app, tag);
    auto* window = ImGui::FindWindowByName(title);
    CHECK(window && window->Active, "requested production popup is visible");
    if (window) frame(app, access(tag), window->GetID(text), window);
}
std::size_t count(Scene& scene) { return scene.getRegistry().view<TagComponent>().size(); }
std::size_t countFile(const fs::path& path) {
    Scene scene("read-back");
    CHECK(SceneSerializer::deserialize(scene, path.string()), "saved scene can be read back");
    return count(scene);
}
void change(EditorApp& app) {
    field(app, SceneData{})->createEntity("unsaved change");
    invoke(app, MarkDirty{}, true);
}
fs::path autosave(EditorApp& app) {
    field(app, LastAutosave{}) = std::chrono::steady_clock::now() - std::chrono::seconds(61);
    invoke(app, Autosave{});
    auto path = invoke(app, AutosavePath{}, field(app, Path{}));
    CHECK(fs::is_regular_file(path), "real autosave writes the dirty scene");
    return path;
}
void initialize(EditorApp& app, const fs::path& root) {
    field(app, Root{}) = root.string();
    field(app, HasProject{}) = true;
    invoke(app, LoadDocument{}, (root / "A.json").u8string(), true);
    invoke(app, EnsureTabs{});
    field(app, Code{}).setProjectRoot(root.u8string());
}

std::string bytes(const fs::path& path) {
    std::string out;
    CHECK(FileUtil::readFile(path, out), "test output can be read");
    return out;
}

void testCodeEditing(const fs::path& root) {
    const auto scripts = root / "Scripts";
    fs::create_directories(scripts);
    CodeEditorPanel panel;
    panel.setProjectRoot(root.u8string());
    const auto source = scripts / "Demo.cpp";
    const auto other = root / "Notes.cpp";
    const auto cFile = scripts / "OnlyText.c";
    for (const auto& file : {source, other, cFile})
        CHECK(FileUtil::writeFileAtomically(file, "int a = 0; int b = 0;"), "text fixtures saved");
    auto& docs = panel.*access(CodeDocs{});
    panel.openFile(source.u8string());
    panel.openFile(other.u8string());
    panel.openFile(cFile.u8string());
    CHECK(docs.size() == 3, "C++ and C are editable");
    if (docs.size() != 3) return;
    CHECK((panel.*access(CodeCheckable{}))(docs[0]) && !(panel.*access(CodeCheckable{}))(docs[1]) &&
          !(panel.*access(CodeCheckable{}))(docs[2]), "only C++ sources under Scripts receive game diagnostics");
    panel.openFile((scripts / "." / "Demo.cpp").u8string());
    CHECK(docs.size() == 3, "alternate paths activate the existing tab");
    auto& doc = docs[0];
    panel.openFind("0");
    auto& replacement = panel.*access(Replacement{});
    std::snprintf(replacement, sizeof(replacement), "42");
    CHECK((panel.*access(ReplaceFound{}))(doc, true) && doc.text == "int a = 42; int b = 42;" && doc.dirty,
          "replace-all uses the currently displayed matches");
    CHECK(panel.saveActive() && bytes(source) == doc.text && !doc.dirty, "save affects the selected source");
    doc.text = std::string(30000, '0');
    ++doc.textVersion;
    std::snprintf(replacement, sizeof(replacement), "%0200d", 1);
    CHECK(!(panel.*access(ReplaceFound{}))(doc, true) && doc.text == std::string(30000, '0'),
          "oversized replace-all is rejected before the result is allocated");
    doc.text = std::string(6000, '0');
    ++doc.textVersion;
    CHECK(!(panel.*access(ReplaceFound{}))(doc, true) && doc.text == std::string(6000, '0'),
          "replace-all cannot create an uneditable single line");
    doc.text = "unsaved";
    doc.dirty = true;
    CHECK(FileUtil::writeFileAtomically(source, "external change"), "simulate another editor");
    CHECK(!panel.saveActive() && doc.dirty && doc.text == "unsaved" && bytes(source) == "external change",
          "a stale tab cannot overwrite an external change or lose its buffer");
    CHECK(!panel.closeAll() && panel.anyDirty(), "closing a dirty code panel requires a decision");

    const auto reject = [&](const fs::path& path, const std::string& contents) {
        CHECK(FileUtil::writeFileAtomically(path, contents), "unsupported file fixture created");
        panel.openFile(path.u8string());
        CHECK(!panel.lastError().empty() && docs.size() == 3 && !panel.isOpen(path.u8string()),
              "unsupported or invalid file is rejected with an explanation");
    };
    reject(root / "source.exe", "text");
    reject(root / "image.png", "text");
    reject(root / "data.json", std::string("x\0y", 3));
    reject(root / "broken.cpp", std::string("\xc0\xaf", 2));
    reject(root / "huge.txt", std::string(AssetTypes::maxTextBytes + 1, 'x'));
    reject(root / "line.txt", std::string(AssetTypes::maxLineBytes + 1, 'x'));
    reject(root.parent_path() / "outside.cpp", "external source");
    std::error_code ec;
    fs::create_symlink(root.parent_path() / "outside.cpp", scripts / "Link.cpp", ec);
    if (!ec) {
        panel.openFile((scripts / "Link.cpp").u8string());
        CHECK(!panel.lastError().empty() && docs.size() == 3, "outside symlink cannot enter the editor");
    }
}

void testTableEditing(const fs::path& root) {
    ProjectInfo project;
    project.name = "Çeviri Projesi";
    project.startScene = "A.json";
    project.formatVersion = ProjectSettings::kFormatVersion;
    CHECK(ProjectSettings::save(root.u8string(), project), "project settings for table test saved");
    EditorApp app; initialize(app, root);
    invoke(app, BindActions{});
    auto& actions = field(app, Actions{});
    auto& table = field(app, Table{});
    auto& rows = table.*access(TableRows{});
    const auto path = root / "translations.csv";
    CHECK(actions.run("project.translations") && table.isOpen() && table.dirty() && !fs::exists(path),
          "the editor action creates a draft and waits for Save");
    if (rows.size() < 2) return;
    CHECK(rows.front().size() == 3 && rows[1][0] == "MENU_START", "example connects a key to its Turkish and English values");
    auto drawTable = [&] {
        ImGui::NewFrame();
        table.draw("auto", {});
        ImGui::Render();
    };
    drawTable(); drawTable();
    CHECK(table.hasFocus(), "the new table receives keyboard focus");
    change(app);
    CHECK(actions.run("scene.save") && !table.dirty() && table.takeSaved() && fs::is_regular_file(path) &&
          field(app, Dirty{}), "Save in the table affects the table alone");
    if (!fs::is_regular_file(path)) return;
    const auto original = bytes(path);
    invoke(app, RefreshTables{}, true);
    invoke(app, SetLanguage{}, "en");
    ProjectInfo reloaded;
    CHECK(ProjectSettings::load(root.u8string(), reloaded) && reloaded.game.language == "en" &&
          Localization::translate("MENU_START") == "Start", "language selection persists and updates game strings");
    auto& language = table.*access(TableLangCode{});
    std::snprintf(language, sizeof(language), "pt-BR");
    (table.*access(TableNewLang{}))();
    CHECK(rows[0].back() == "pt_br" && rows[1].size() == 4, "a language adds a cell to each row");
    std::snprintf(language, sizeof(language), "PT_br");
    (table.*access(TableNewLang{}))();
    CHECK(rows[0].size() == 4 && !table.message().empty(), "equivalent language codes cannot be duplicated");
    (table.*access(TableNewKey{}))();
    (table.*access(TableNewKey{}))();
    drawTable();
    CHECK(rows.size() == 4 && rows[2][0] != rows[3][0], "consecutive new keys are distinct");
    rows.back()[0] = " MENU_START ";
    CHECK(!table.save() && table.dirty() && bytes(path) == original && !table.message().empty(),
          "duplicate key reports row information and preserves the saved file");
    rows.back() = {"HELP", "Yardım, bilgi", "Help \"info\"", ""};
    rows[2] = {"END", "Bitti", "End", ""};
    CHECK(table.save() && Localization::parseCsv(bytes(path)) == rows, "CSV save roundtrips quotes, commas and empty cells");
    invoke(app, RefreshTables{}, true);
    invoke(app, SetLanguage{}, "pt_br");
    CHECK(Localization::translate("HELP") == "Yardım, bilgi", "an empty regional translation falls back to the first value");
    const auto nested = root / "translations" / "menu.CSV";
    fs::create_directories(nested.parent_path());
    CHECK(FileUtil::writeFileAtomically(nested, "key,tr,en\nMENU_START,Başla,Play\n"), "secondary table saved");
    invoke(app, RefreshTables{}, true);
    invoke(app, SetLanguage{}, "en");
    CHECK(Localization::translate("MENU_START") == "Play", "nested table takes precedence after root table");
    const auto revision = Localization::revision();
    CHECK(FileUtil::writeFileAtomically(nested, "key,tr,en\nA,a,b\nA,c,d\n"), "invalid nested table saved externally");
    invoke(app, RefreshTables{}, true);
    CHECK(Localization::revision() == revision && Localization::translate("MENU_START") == "Play",
          "invalid edits to a secondary table preserve the complete active translation set");
    CHECK(FileUtil::writeFileAtomically(nested, "key,tr,en\nMENU_START,Başla,Play\n"), "secondary table restored");
    rows[1][1] = "Yeniden başla";
    (table.*access(TableChanged{}))();
    std::string error;
    CHECK(!table.open(nested.u8string(), &error) && !error.empty() && table.dirty(),
          "opening another table cannot discard work");
    auto& code = field(app, Code{});
    code.openFile(path.u8string());
    auto& docs = code.*access(CodeDocs{});
    if (!docs.empty()) {
        docs.front().dirty = true;
        const auto before = bytes(path);
        CHECK(!invoke(app, SaveDocuments{}, error) && !error.empty() && bytes(path) == before &&
              docs.front().dirty && field(app, Dirty{}) && table.dirty(), "conflicting CSV buffers veto all writes");
        docs.front().dirty = false;
    }
    CHECK(FileUtil::writeFileAtomically(path, original), "another program replaces CSV");
    CHECK(!table.save() && bytes(path) == original && table.dirty(), "external CSV change never overwritten");
    const auto settings = bytes(root / "project.json");
    CHECK(FileUtil::writeFileAtomically(root / "project.json", "{broken"), "malformed settings fixture");
    invoke(app, SetLanguage{}, "tr");
    CHECK(Localization::language() == "en" && bytes(root / "project.json") == "{broken",
          "failed settings change leaves the active language and damaged project intact");
    CHECK(FileUtil::writeFileAtomically(root / "project.json", settings), "settings restored");
    Localization::clear();
    Localization::setLanguage("auto");
}

void testExportDialog(const fs::path& root) {
    EditorApp app; initialize(app, root);
    invoke(app, BindActions{});
    auto& actions = field(app, Actions{});
    auto& restricted = field(app, Restricted{});
    std::string error;
    restricted = true;
    CHECK(!actions.run("game.export") && !invoke(app, StartExport{}, error) && !error.empty(),
          "untrusted projects cannot start either exporter");
    restricted = false;
    CHECK(actions.run("game.export") && field(app, ShowExport{}), "export action opens production dialog");
    draw(app, DrawExport{});
    draw(app, DrawExport{});
    auto& settings = field(app, ExportSettings{});
    auto& name = field(app, ExportName{});
    auto& scene = field(app, ExportScene{});
    auto& dir = field(app, ExportDir{});
    CHECK(name == "Çeviri Projesi" && scene == "A.json" && dir == "export" &&
          settings.mode == Publisher::Mode::Standard && settings.preview, "export dialog loads project details and safe defaults");
    const auto before = bytes(root / "project.json");
    name = "CON.txt";
    CHECK(!invoke(app, StartExport{}, error) && !error.empty(), "Windows reserved names rejected before export");
    name = "Örnek Oyun";
    dir = ".";
    CHECK(!invoke(app, StartExport{}, error) && !error.empty(), "refuse to export over the project");
    dir = "export";
    scene = "../A.json";
    CHECK(!invoke(app, StartExport{}, error) && !error.empty(), "out-of-project scene rejected");
    scene = "project.json";
    CHECK(!invoke(app, StartExport{}, error) && !error.empty(), "a settings file is not a playable scene");
    scene = "A.json";
    settings.mode = Publisher::Mode::Steam;
    settings.appId = "1";
    settings.depotId = "4294967296";
    CHECK(!invoke(app, StartExport{}, error) && !error.empty(), "SteamPipe rejects an overflowing DepotID");
    CHECK(!field(app, ExportJob{}) && bytes(root / "project.json") == before,
          "invalid export options do not spawn a job or modify the saved project");
    button(app, DrawExport{}, "Oyunu Dışa Aktar", "İptal");
    CHECK(GImGui->OpenPopupStack.empty(), "Cancel closes export dialog");
}

void testSceneViews(const fs::path& root) {
    EditorApp app; initialize(app, root);
    const auto original = field(app, Path{});
    const auto landscape = (root / "Landscape.json").u8string();
    Scene scene("Landscape");
    scene.createEntity("Camera").addComponent<Camera3DComponent>().primary = true;
    CHECK(SceneSerializer::serializeNew(scene, landscape), "3D tab fixture saved");
    field(app, ScenePosition{}) = {87.f, 37.f};
    field(app, SceneZoom{}) = 2.5f;
    field(app, FramePending{}) = true;
    invoke(app, OpenTab{}, landscape);
    CHECK(field(app, SceneView3D{}) && !field(app, FramePending{}),
          "new 3D tab cannot inherit a pending 2D camera fit");
    auto& camera = field(app, SceneCamera3D{});
    camera.orthographic = true;
    camera.pivot = {11.f, 6.f, 8.f};
    camera.distance = 72.f;
    field(app, SceneDrag3D{}) = true;
    invoke(app, OpenTab{}, original);
    CHECK(!field(app, SceneView3D{}) && field(app, FramePending{}) && !field(app, SceneDrag3D{}) &&
          field(app, SceneZoom{}) == 2.5f && field(app, ScenePosition{}) == glm::vec2(87.f, 37.f),
          "switching to a 2D tab restores its camera state and ends any previous 3D drag");
    field(app, FramePending{}) = false;
    field(app, SceneCamera3D{}) = EditorCamera3D{};
    invoke(app, OpenTab{}, landscape);
    CHECK(field(app, SceneView3D{}) && camera.orthographic && camera.distance == 72.f &&
          camera.pivot == glm::vec3(11.f, 6.f, 8.f), "each 3D tab keeps its own camera");
    invoke(app, OpenTab{}, (root / "Missing.json").u8string());
    CHECK(field(app, SceneView3D{}) && camera.distance == 72.f && field(app, Tabs{}).size() == 2,
          "a failed tab open preserves the 3D view");
    invoke(app, RequestClose{}, field(app, Active{}));
    CHECK(!field(app, SceneView3D{}) && field(app, Path{}) == original && !field(app, FramePending{}),
          "closing a 3D tab restores the neighboring 2D view");
    invoke(app, OpenTab{}, landscape);
    invoke(app, RequestClose{}, 0);
    invoke(app, RequestClose{}, 0);
    CHECK(!field(app, SceneView3D{}) && field(app, SceneData{})->getPrimaryCamera() != entt::null,
          "closing the last 3D tab opens a usable 2D scene");
}

// Kutuyu gövdesinden tutup sürükleme; bırakıldığı an imleç, nesneyle birlikte
// gelen tutamacın üstünde.
void testFreeDrag3D(const fs::path& root) {
    EditorApp app; initialize(app, root);
    auto& scene = *field(app, SceneData{});
    auto box = scene.createEntity("Box");
    box.addComponent<MeshRendererComponent>();
    field(app, SceneView3D{}) = true;
    field(app, ViewHovered{}) = true;
    field(app, SnapOn{}) = true;
    field(app, SnapMove3D{}) = 2.f;
    auto& camera = field(app, SceneCamera3D{});
    camera = EditorCamera3D{};
    camera.distance = 4.f;
    invoke(app, PushHistory{}, false);
    const auto depth = field(app, History{}).undoDepth();
    auto screen = [&](const glm::vec3& world) {
        glm::vec2 out(0.f);
        Gizmo3D::project(invoke(app, GizmoView{}), world, out);
        return out;
    };
    auto& io = ImGui::GetIO();
    const bool trickle = io.ConfigInputTrickleEventQueue;
    io.ConfigInputTrickleEventQueue = false;   // bir adımın bütün olayları aynı karede
    auto step = [&](const glm::vec2& mouse, bool down, bool alt = false) {
        io.AddKeyEvent(ImGuiMod_Alt, alt);
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        invoke(app, Input3D{}, mouse, down);
        if (!down) field(app, LeftPress{}) = false;   // drawViewport karenin sonunda sıfırlar
        ImGui::Render();
    };
    const glm::vec3 grip(-0.45f, 0.5f, 0.3f), eye = camera.position();
    auto dragTo = [&](const glm::vec3& offset, bool alt) {
        const glm::vec3 from = box.getComponent<TransformComponent>().position;
        step(screen(grip + from), false);
        step(screen(grip + from), true);
        CHECK(field(app, LeftPress{}) && field(app, SelectionId{}) == box.getHandle(), "the box body is grabbed, not a handle");
        // İmleç ışınının sürükleme düzlemini (y = 0) kestiği yer.
        const glm::vec3 hit = eye + (grip + from - eye) * (eye.y / (eye.y - grip.y));
        step(screen(hit + offset * 0.6f), true);
        step(screen(hit + offset), true);
        CHECK(field(app, SceneDrag3D{}) && glm::length(box.getComponent<TransformComponent>().position - from - offset) < 1e-3f,
              "the dragged box follows the cursor in snap steps");
        step(screen(box.getComponent<TransformComponent>().position), false, alt);
    };
    dragTo({ 2.f, 0.f, 0.f }, false);
    CHECK(!field(app, SceneDrag3D{}) && field(app, History{}).undoDepth() == depth + 1,
          "releasing over a gizmo handle still ends the drag as one undo step");
    dragTo({ -2.f, 0.f, 0.f }, true);
    CHECK(!field(app, SceneDrag3D{}) && field(app, History{}).undoDepth() == depth + 2,
          "releasing while Alt is held still ends the drag as one undo step");
    step({ 5.f, 5.f }, false);
    io.ConfigInputTrickleEventQueue = trickle;
}

void testFirstScene(const fs::path& root) {
    fs::create_directories(root);
    auto open = [&](EditorApp& app) {
        field(app, Root{}) = root.u8string();
        field(app, HasProject{}) = true;
        invoke(app, EmptyProject{});
        invoke(app, EnsureTabs{});
    };
    const int world = static_cast<int>(EntityTemplates::SceneKind::World3D);
    fs::path recovery;
    {
        EditorApp app;
        open(app);
        CHECK(field(app, NewScenePrompt{}) && !field(app, RecoveryPrompt{}), "empty project offers a first scene");
        change(app);
        recovery = autosave(app);
        CHECK(!invoke(app, CreateScene{}, "Sahne", world) && !fs::exists(root / "Sahne.json") &&
              field(app, Dirty{}), "an edited untitled scene keeps its save path");
    }
    {
        EditorApp app;
        open(app);
        CHECK(!field(app, NewScenePrompt{}) && field(app, RecoveryPrompt{}) &&
              fs::u8path(field(app, RecoverPath{})) == recovery, "an unsaved first scene takes priority over new scene");
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Geri yükle");
        CHECK(field(app, Dirty{}) && count(*field(app, SceneData{})) == 2 && !field(app, NewScenePrompt{}),
              "the restored first scene is editable without a second modal");
    }
    {
        std::string copy;
        FileUtil::readFile(recovery, copy);
        std::ofstream(recovery, std::ios::binary) << "{ bozuk";
        EditorApp app;
        open(app);
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Geri yükle");
        CHECK(field(app, NewScenePrompt{}) && !field(app, Dirty{}) && fs::exists(recovery),
              "an unreadable recovery copy still leads to the first scene window");
        std::ofstream(recovery, std::ios::binary) << copy;
    }
    {
        EditorApp app;
        open(app);
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Yok say");
        CHECK(field(app, NewScenePrompt{}) && !fs::exists(recovery), "discarding the recovery offers templates again");
        CHECK(invoke(app, CreateScene{}, "Sahne", world), "the first scene can use the placeholder name");
        const auto path = root / "Sahne.json";
        CHECK(field(app, Tabs{}).size() == 1 && field(app, SceneData{})->getPrimaryCamera3D() != entt::null &&
              count(*field(app, SceneData{})) == countFile(path), "template replaces the blank document in place");
        change(app);
        CHECK(invoke(app, Save{}) && countFile(path) == count(*field(app, SceneData{})),
              "the new template revision is available to the next save");
    }
}

// Ekran kartı hatasında çağrılan kayıt: bütün sekmeler, kod ve çeviri tablosu.
void testDeviceLostRecovery(const fs::path& root) {
    fs::create_directories(root / "Scripts");
    Scene initial("probe"); initial.createEntity("saved entity");
    for (const char* name : { "A.json", "B.json", "C.json" })
        CHECK(SceneSerializer::serialize(initial, (root / name).u8string()), "recovery fixture saved");
    CHECK(FileUtil::writeFileAtomically(root / "Scripts/Hero.cpp", "int a;"), "script fixture saved");
    {
        EditorApp app; initialize(app, root);
        auto& table = field(app, Table{});
        CHECK(table.openOrCreate(root.u8string()), "new translation table is dirty");
        auto& rows = table.*access(TableRows{});
        rows.push_back({"MENU_START", "Taslak, \"bir\"\nikinci satır", ""});
        const auto folder = fs::canonical(root) / ".crowengine/autosave";
        const auto report = invoke(app, RecoveryWrite{});
        CHECK(report.saved == 1 && report.failed.empty() && table.dirty() && !fs::exists(root / "translations.csv") &&
              Localization::parseCsv(bytes(folder / "translations.unsaved.csv")) == rows,
              "device loss preserves all CSV cells even when a duplicate key prevents a normal save");
        const auto first = bytes(folder / "translations.unsaved.csv");
        rows.back()[0] = "NEW_KEY";
        CHECK(invoke(app, RecoveryWrite{}).saved == 1 && bytes(folder / "translations.unsaved.csv") == first &&
              Localization::parseCsv(bytes(folder / "translations.unsaved-2.csv")) == rows,
              "a second recovery does not replace the first CSV draft");
    }
    {
        EditorApp app; initialize(app, root);
        change(app);
        invoke(app, OpenTab{}, (root / "B.json").u8string());
        change(app); change(app);
        invoke(app, OpenTab{}, (root / "C.json").u8string());
        auto& code = field(app, Code{});
        code.openFile((root / "Scripts/Hero.cpp").u8string());
        auto& docs = code.*access(CodeDocs{});
        CHECK(docs.size() == 1, "script opened");
        if (docs.empty()) return;
        docs[0].text = "int a; int b;";
        docs[0].dirty = true;
        const auto copies = invoke(app, RecoveryWrite{});
        CHECK(copies.saved == 3 && copies.failed.empty(), "both dirty scenes and the script are written, the clean tab is not");
        const auto folder = fs::canonical(root) / ".crowengine/autosave";
        CHECK(countFile(folder / "A.json") == 2 && countFile(folder / "B.json") == 3 && !fs::exists(folder / "C.json") &&
              bytes(folder / "Scripts/Hero.cpp.unsaved") == "int a; int b;", "recovery copies hold the unsaved content");
        CHECK(countFile(root / "A.json") == 1 && bytes(root / "Scripts/Hero.cpp") == "int a;", "the originals are untouched");
    }
    EditorApp next; initialize(next, root);
    invoke(next, OpenTab{}, (root / "B.json").u8string());
    CHECK(!field(next, RecoverPath{}).empty(), "the next session offers the copy of a background tab");
}

void testSceneDiskChanges(const fs::path& root) {
    fs::create_directories(root);
    const auto a = root / "A.json";
    const auto b = root / "B.json";
    Scene sample("first"); sample.createEntity("hero");
    CHECK(SceneSerializer::serializeNew(sample, a.u8string()) &&
          SceneSerializer::serializeNew(sample, b.u8string()), "disk conflict fixtures saved");
    EditorApp app; initialize(app, root);
    change(app);
    const auto recovery = autosave(app);
    const auto stamp = fs::last_write_time(a);
    const auto before = bytes(a);
    auto edited = before;
    const auto name = edited.find("hero");
    CHECK(name != std::string::npos, "fixture has a known entity name");
    if (name == std::string::npos) return;
    edited.replace(name, 4, "wolf");
    FileUtil::writeFileAtomically(a, edited);
    fs::last_write_time(a, stamp);
    CHECK(!invoke(app, Save{}) && field(app, Dirty{}) && bytes(a) == edited && fs::exists(recovery),
          "save protects an external edit even with the same size and timestamp");
    invoke(app, OpenTab{}, b.u8string());
    change(app);
    std::string error;
    CHECK(!invoke(app, SaveDocuments{}, error) && !error.empty() && bytes(a) == edited &&
          bytes(b) == before && field(app, Dirty{}) && fs::exists(recovery),
          "save all preflights inactive scene tabs before changing any document");
    FileUtil::writeFileAtomically(a, before);
    CHECK(invoke(app, SaveDocuments{}, error) && !field(app, Dirty{}) && !fs::exists(recovery) &&
          countFile(a) == 2 && countFile(b) == 2, "both documents can save after a resolved conflict");
    change(app);
    CHECK(invoke(app, Save{}) && countFile(b) == 3, "own save advances the disk revision");
    fs::rename(b, root / "Moved.json");
    change(app);
    CHECK(!invoke(app, Save{}) && field(app, Dirty{}) && !fs::exists(b),
          "save does not silently resurrect a moved document");

    EditorApp blank; initialize(blank, root);
    invoke(blank, LoadBlank{});
    const auto taken = fs::u8path(field(blank, Path{}));
    change(blank);
    CHECK(FileUtil::writeFileAtomically(taken, "another document") && !invoke(blank, Save{}) &&
          bytes(taken) == "another document" && field(blank, Dirty{}),
          "an untitled scene never overwrites a file created after opening the scene");
}

void testSceneReferenceEdits(const fs::path& root) {
    fs::create_directories(root / "art");
    const auto path = root / "A.json";
    const auto script = root / "Hero.cpp";
    Scene scene("probe");
    scene.createEntity("art/a.png");
    CHECK(SceneSerializer::serializeNew(scene, path.u8string()) &&
          FileUtil::writeFileAtomically(root / "art/a.png", "dummy") &&
          FileUtil::writeFileAtomically(script, "auto texture = \"art/a.png\";"),
          "asset reference fixtures created");
    EditorApp app; initialize(app, root);
    auto& editor = field(app, Code{});
    editor.openFile(script.u8string());
    auto& docs = editor.*access(CodeDocs{});
    CHECK(docs.size() == 1, "script with a reference opens");
    if (docs.empty()) return;
    change(app);
    docs.front().text += "\n// unsaved";
    docs.front().dirty = true;
    const auto move = [&](const std::string& from, const std::string& to) {
        const AssetRefactor::Move op{from, to, false};
        const auto result = AssetRefactor::move(root, op, true);
        CHECK(result.ok, "project move completed");
        if (result.ok) invoke(app, AfterMove{}, op, result, true);
    };
    move("art/a.png", "art/b.png");
    std::string error;
    CHECK(invoke(app, SaveDocuments{}, error) && bytes(path).find("art/b.png") != std::string::npos &&
          bytes(script).find("art/b.png") != std::string::npos && bytes(script).find("unsaved") != std::string::npos,
          "a project rename does not conflict with local scene and code edits");
    change(app);
    const auto oldCopy = autosave(app);
    move("A.json", "Moved.json");
    const auto copy = invoke(app, AutosavePath{}, field(app, Path{}));
    CHECK(copy != oldCopy && fs::is_regular_file(copy) && !fs::exists(oldCopy) && invoke(app, Save{}) &&
          !fs::exists(copy), "renaming a dirty scene carries its recovery copy and revision along");
    const auto moved = root / "Moved.json";
    change(app);
    docs.front().text += "\n// pending";
    docs.front().dirty = true;
    FileUtil::writeFileAtomically(moved, bytes(moved) + "\n");
    FileUtil::writeFileAtomically(script, bytes(script) + "\n// external");
    move("art/b.png", "art/c.png");
    CHECK(!invoke(app, Save{}) && field(app, Dirty{}) &&
          !editor.saveAll() && docs.front().dirty && bytes(script).find("external") != std::string::npos,
          "renaming an asset cannot mask unrelated external edits to a scene or script");
}

void testSceneTextChanges(const fs::path& root) {
    fs::create_directories(root);
    const auto a = (root / "A.json").u8string(), b = (root / "B.json").u8string();
    Scene source("text"); source.createEntity("first");
    CHECK(SceneSerializer::serializeNew(source, a) && SceneSerializer::serializeNew(source, b),
          "scene text fixtures saved");
    EditorApp app; initialize(app, root);
    invoke(app, OpenTab{}, b);
    source.createEntity("camera").addComponent<Camera3DComponent>().primary = true;
    SceneSerializer::serialize(source, a);
    invoke(app, EditedScene{}, a);
    CHECK(field(app, Path{}) == b && count(*field(app, SceneData{})) == 1,
          "editing another tab in text does not replace the current scene");
    invoke(app, OpenTab{}, a);
    CHECK(count(*field(app, SceneData{})) == 2 && field(app, SceneView3D{}) && !field(app, Dirty{}),
          "returning to the edited tab refreshes its data and view");
    field(app, PlayingFlag{}) = true;
    source.createEntity("after play");
    SceneSerializer::serialize(source, a);
    invoke(app, EditedScene{}, a);
    CHECK(count(*field(app, SceneData{})) == 2, "play defers a scene reload");
    field(app, PlayingFlag{}) = false;
    invoke(app, RefreshSceneText{});
    CHECK(count(*field(app, SceneData{})) == 3 && invoke(app, Save{}), "stopping play accepts the new revision");
    change(app);
    invoke(app, OpenTab{}, b);
    SceneSerializer::serialize(source, a);
    invoke(app, EditedScene{}, a);
    invoke(app, OpenTab{}, a);
    CHECK(field(app, EditedPrompt{}) && field(app, Dirty{}) && count(*field(app, SceneData{})) == 4,
          "a text write cannot silently erase an inactive visual edit");
}

void testModelDrop(const fs::path& root) {
    fs::create_directories(root);
    const auto samples = fs::u8path(CROWENGINE_TEST_SOURCE_DIR) / "templates";
    const auto robot = samples / "kristal3d/Models/Robot.glb";
    const auto texture = samples / "sonfener/art/player.png";
    const auto oldDir = fs::current_path();
    fs::current_path(root);
    Scene source("drop");
    source.createEntity("camera").addComponent<Camera3DComponent>().primary = true;
    CHECK(SceneSerializer::serializeNew(source, (root / "A.json").u8string()), "drop fixture saved");
    EditorApp app; initialize(app, root);
    auto& panel = field(app, AssetsPanel{});
    panel.setRoot(root.u8string());
    field(app, OnViewport{}) = true;
    field(app, DropPoint{}) = {640.f, 360.f};
    field(app, FilesDropped{}) = {robot.u8string(), texture.u8string()};
    invoke(app, ImportDrop{});
    auto& scene = *field(app, SceneData{});
    auto& reg = scene.getRegistry();
    const auto id = field(app, SelectionId{});
    CHECK(fs::is_regular_file(root / "Robot.glb") && fs::is_regular_file(root / "player.png") &&
          field(app, FilesDropped{}).empty(), "external drop copies the model and companion files");
    const bool animated = reg.valid(id) && reg.all_of<MeshRendererComponent, Animator3DComponent>(id);
    CHECK(animated && count(scene) == 2 && reg.get<MeshRendererComponent>(id).modelPath == "Robot.glb" &&
          reg.storage<SpriteComponent>().empty(), "OS file drop adds the animated model without spawning its textures");
    if (animated) {
        const auto clips = Animation3D::clips(reg, id);
        CHECK(clips.size() == 6 && Animation3D::play(reg, id, "Koş", 0.f),
              "distributed GLB has six selectable embedded clips");
        Animation3D::update(scene, 0.15f);
        CHECK(Animation3D::pose(reg, id) && reg.get<Animator3DComponent>(id).time > 0.f,
              "the imported robot advances a skeletal pose");
    }
    field(app, SceneView3D{}) = false;
    invoke(app, DropAt{}, (root / "Robot.glb").u8string(), glm::vec2(22.f, 55.f));
    CHECK(count(scene) == 2 && field(app, Status{}).find("3D") != std::string::npos,
          "2D view explains how to place a model without creating an invisible object");
    field(app, SceneView3D{}) = true;
    field(app, PlayingFlag{}) = true;
    invoke(app, DropAt{}, (root / "Robot.glb").u8string(), glm::vec2(22.f, 55.f));
    CHECK(count(scene) == 2, "a drop cannot edit a scene while playing");
    field(app, PlayingFlag{}) = false;
    CHECK(invoke(app, Save{}), "the imported scene can be saved");
    Scene reopened("model");
    CHECK(SceneSerializer::deserialize(reopened, (root / "A.json").u8string()) &&
          reopened.getRegistry().storage<Animator3DComponent>().size() == 1,
          "the imported model animation survives save and reopen");
    const auto outside = root.parent_path() / "Dropped";
    fs::create_directories(outside);
    const auto gltf = outside / "bot.gltf", bin = outside / "bot.bin";
    const float tri[] = {0,0,0, 1,0,0, 0,1,0};
    const std::string buffer(reinterpret_cast<const char*>(tri), sizeof(tri));
    const std::string model = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":"bot.bin"}],
        "bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,
        "count":3,"type":"VEC3"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"nodes":[{"mesh":0}]})";
    CHECK(FileUtil::writeFileAtomically(gltf, model) && FileUtil::writeFileAtomically(bin, buffer) &&
          FileUtil::writeFileAtomically(root / "bot.gltf", "{}"), "model overwrite fixture saved");
    auto answer = [&](const char* label) {
        frame(panel, &AssetPanel::drawOverwritePopup);
        frame(panel, &AssetPanel::drawOverwritePopup);
        auto* window = ImGui::FindWindowByName("Dosya Zaten Var");
        CHECK(window && window->Active, "production import confirmation is visible");
        if (window) frame(panel, &AssetPanel::drawOverwritePopup, window->GetID(label), window);
        invoke(app, ImportDrop{});
    };
    field(app, FilesDropped{}) = {gltf.u8string(), bin.u8string()};
    invoke(app, ImportDrop{});
    invoke(app, ImportDrop{});
    CHECK(panel.importPending() && !field(app, FilesDropped{}).empty() && !fs::exists(root / "bot.bin") &&
          count(scene) == 2, "a pending overwrite keeps the rest of the drop and defers scene creation");
    answer("Üzerine Yaz");
    CHECK(!panel.importPending() && field(app, FilesDropped{}).empty() && bytes(root / "bot.gltf") == model &&
          bytes(root / "bot.bin") == buffer && count(scene) == 3, "model is added exactly once after its buffer");
    field(app, FilesDropped{}) = {gltf.u8string(), bin.u8string(), (outside / "last.txt").u8string()};
    CHECK(FileUtil::writeFileAtomically(outside / "last.txt", "last"), "trailing file fixture");
    invoke(app, ImportDrop{});
    answer("Üzerine Yaz");
    CHECK(panel.importPending() && count(scene) == 3 && !fs::exists(root / "last.txt"),
          "the next conflict waits for a separate decision");
    answer("İptal");
    CHECK(!panel.importPending() && field(app, FilesDropped{}).empty() && bytes(root / "last.txt") == "last" &&
          count(scene) == 3, "cancelling a companion file skips the model and continues with later files");
    MeshLibrary::shutdown();
    fs::current_path(oldDir);
}

void testSheetEditing(const fs::path& root) {
    const auto sheet = fs::u8path(CROWENGINE_TEST_SOURCE_DIR) / "templates/sonfener/art/player.png";
    EditorApp app; initialize(app, root);
    auto& scene = *field(app, SceneData{});
    auto& slicer = field(app, SlicePanel{});
    const auto entity = scene.createEntity("sheet");
    auto& sprite = scene.getRegistry().emplace<SpriteComponent>(entity.getHandle());
    sprite.size = glm::vec2(720.f, 48.f);
    sprite.texturePath = sheet.u8string();
    slicer.open(scene, sprite.texturePath, entity.getHandle());
    auto& grid = slicer.*access(SliceGrid{});
    auto& clips = slicer.*access(SliceClips{});
    CHECK(grid.columns == 15 && grid.rows == 1, "Son Fener player sheet detects 15 cells automatically");
    clips = {{"Walk", {2, 3, 4}, 8.f, true}};
    const auto apply = [&] { return (slicer.*access(ApplySlice{}))(scene, glm::vec2(0), nullptr); };
    CHECK(apply() && sprite.size == glm::vec2(48.f, 48.f),
          "slicing the original full-size sprite displays a cell, not a stretched sheet");
    auto& anim = scene.getRegistry().get<SpriteAnimationComponent>(entity.getHandle());
    CHECK(anim.activeClip() && anim.clip == "Walk" && anim.currentFrame == 2 &&
          anim.frameCount == 15 && anim.sheetSize == glm::vec2(720.f, 48.f),
          "a named sheet clip starts at the selected frame");
    sprite.size = {24.f, 24.f};
    CHECK(apply() && sprite.size == glm::vec2(24.f), "edits preserve a custom sprite size");
    grid.columns = 3;
    CHECK(!apply() && anim.columns == 15, "out-of-sheet clip rejected before changing the sprite");
    grid.columns = grid.rows = std::numeric_limits<int>::max();
    CHECK(!apply() && anim.columns == 15, "excessive sheet grid rejected without overflow or allocation");
    SpriteAnimationComponent huge;
    huge.columns = huge.rows = std::numeric_limits<int>::max();
    CHECK(huge.sheetFrameCount() == std::numeric_limits<int>::max() && huge.displayFrame() == 0,
          "runtime does not overflow for extreme imported column and row counts");
    CHECK(SpriteSheet::previewIndex(15, std::numeric_limits<float>::max(), true, 1.e15) < 15 &&
          SpriteSheet::previewIndex(3, 1.f, false, 4.0) == 2 && SpriteSheet::previewIndex(0, 8.f, true, 3.0) == 0,
          "preview handles extreme rates, the end of a clip, and empty selections");
    invoke(app, OpenTab{}, (root / "B.json").u8string());
    CHECK(!slicer.isOpen(), "the sprite sheet cannot be applied to another scene after a tab switch");
    CHECK(!AssetTypes::isModel(".fbx") && std::string(FileGuide::unsupportedFormat(".fbx")).find("GLB") != std::string::npos &&
          !AssetTypes::isImage(".webp") && std::string(FileGuide::unsupportedFormat("webp")).find("PNG") != std::string::npos,
          "unsupported model and sprite formats have conversion guidance");
}

void testSaveAs(const fs::path& root) {
    EditorApp app; initialize(app, root);
    invoke(app, OpenTab{}, (root / "B.json").u8string());
    change(app);
    const auto previous = field(app, Path{});
    const auto old = bytes(root / "A.json");
    const auto recovery = autosave(app);
    CHECK(FileUtil::writeFileAtomically(root / "data.json", "{}"), "non-scene JSON saved");
    field(app, OpenSaveAs{}) = true;
    draw(app, DrawSaveAs{});
    draw(app, DrawSaveAs{});
    auto attempt = [&](const char* name) {
        // Deactivate the focused InputText before replacing its external buffer.
        ImGui::ClearActiveID();
        draw(app, DrawSaveAs{});
        auto& input = field(app, SaveAsName{});
        std::snprintf(input, sizeof(input), "%s", name);
        button(app, DrawSaveAs{}, "Sahneyi Farklı Kaydet", "Kaydet");
        CHECK(std::string(input) == name, "Save As used the requested filename");
    };
    attempt("A.json");
    attempt("data");
    attempt("project");
    CHECK(field(app, Path{}) == previous && field(app, Dirty{}) && fs::is_regular_file(recovery) &&
          bytes(root / "A.json") == old && bytes(root / "data.json") == "{}",
          "Save As protects open tabs, settings and non-scene data");
    attempt("ForestCopy.json");
    CHECK(!field(app, Dirty{}) && fs::u8path(field(app, Path{})).filename() == "ForestCopy.json" &&
          !fs::exists(recovery) && countFile(root / "ForestCopy.json") == count(*field(app, SceneData{})),
          "Save As commits exactly one .json suffix and clears only the old recovery on success");
    CHECK(GImGui->OpenPopupStack.empty(), "Save As closes after a successful write");
}

void testCreationAndRecovery(const fs::path& root) {
    const auto folder = root / "Creation";
    fs::create_directories(folder);
    AssetPanel panel;
    panel.setRoot(folder.u8string());
    panel.*access(NewKind{}) = 3;
    auto& filename = panel.*access(NewName{});
    auto createScene = [&](const char* name) {
        std::snprintf(filename, sizeof(filename), "%s", name);
        return (panel.*access(CreateFileInPanel{}))();
    };
    std::string opened;
    panel.onOpenScene = [&](const std::string& file) { opened = file; };
    CHECK(!createScene("data.txt") && !createScene("project.json") && !createScene("NUL.json") &&
          !createScene("X.prefab.json") && !createScene("../A") && fs::is_empty(folder),
          "scene creation rejects unsupported extensions, metadata and nonportable paths");
    CHECK(createScene("Forest.JSON") && fs::u8path(opened).filename() == "Forest.json",
          "project panel creates and opens an unambiguous scene");
    Scene scene("new");
    CHECK(SceneSerializer::deserialize(scene, opened) && scene.getPrimaryCamera() != entt::null,
          "a scene created from the project panel has a playable camera");
    if (!opened.empty()) {
        const auto original = bytes(fs::u8path(opened));
        scene.createEntity("not to save");
        CHECK(!createScene("Forest") && !SceneSerializer::serializeNew(scene, opened) &&
              bytes(fs::u8path(opened)) == original, "a new scene cannot replace an existing file");
    }

    EditorApp app; initialize(app, root);
    const auto bad = root / "Sahne.json";
    const auto copy = invoke(app, AutosavePath{}, bad.u8string());
    const auto nested = invoke(app, AutosavePath{}, (root / "A" / "B.json").u8string());
    CHECK(!nested.empty() && nested != invoke(app, AutosavePath{}, (root / "A_B.json").u8string()),
          "autosave keeps nested scene names distinct");
    if (copy.empty()) { CHECK(false, "safe recovery path available"); return; }
    fs::create_directories(copy.parent_path());
    CHECK(FileUtil::writeFileAtomically(copy, bytes(root / "A.json")) &&
          FileUtil::writeFileAtomically(bad, "{damaged"), "older autosave and damaged scene saved");
    invoke(app, RecoverUnreadable{}, bad.u8string());
    button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Geri yükle");
    CHECK(field(app, Dirty{}) && fs::u8path(field(app, Path{})).filename() == "Sahne2.json" &&
          invoke(app, Save{}) && bytes(bad) == "{damaged" && countFile(root / "Sahne2.json") == countFile(root / "A.json"),
          "recovery saves a new file without overwriting the damaged scene");
    const auto saves = root / ".crowengine" / "saves";
    fs::create_directories(saves);
    CHECK(FileUtil::writeFileAtomically(saves / "slot.dat", "slot"), "test save created");
    auto confirm = [&](const char* label) {
        field(app, ConfirmClear{}) = true;
        button(app, DrawClear{}, "Oyun kayıtları silinsin mi?", label);
    };
    confirm("Vazgeç");
    CHECK(fs::exists(saves / "slot.dat"), "cancel preserves saved games");
    confirm("Kayıtları sil");
    CHECK(!fs::exists(saves) && fs::exists(copy), "confirmation clears just this project's game saves");
    std::error_code ec;
    fs::create_directory_symlink(folder, saves, ec);
    if (!ec) {
        confirm("Kayıtları sil");
        CHECK(fs::is_symlink(saves) && fs::exists(folder / "Forest.json"), "save directory links are never traversed");
    }
    fs::create_directory_symlink(folder, copy.parent_path() / "Redirect", ec);
    if (!ec)
        CHECK(invoke(app, AutosavePath{}, (root / "Redirect" / "Forest.json").u8string()).empty(),
              "recovery directories cannot redirect a write or deletion");
}

int main() {
    const TestHarness::Init harness("Editor document dialogs");
    fs::path root = fs::temp_directory_path() / ("crowengine_editor_documents_" +
        std::to_string(Process::currentId()) + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    Scene initial("probe"); initial.createEntity("saved entity");
    CHECK(SceneSerializer::serialize(initial, (root / "A.json").string()), "fixture A saved");
    CHECK(SceneSerializer::serialize(initial, (root / "B.json").string()), "fixture B saved");
    ImGui::CreateContext();
    auto& io = ImGui::GetIO(); io.DisplaySize = {1280, 800}; io.DeltaTime = 1.f / 60;
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    io.Fonts->AddFontDefault();
    unsigned char* pixels; int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    {
        EditorApp app;
        invoke(app, MeasureFrame{}, 0.2f);
        CHECK(app.getDeltaTime() == 0.05f && app.getFrameTimeMS() == 200.f && app.getFPS() == 5.f,
              "a 200 ms stall remains visible without increasing the simulation step");
        invoke(app, MeasureFrame{}, 0.01f);
        CHECK(app.getFPS() > 5.f && app.getFPS() < 6.f && app.getDeltaTime() == 0.01f,
              "FPS uses a moving average of actual frame durations");
    }
    {
        EditorApp app; initialize(app, root);
        invoke(app, OpenTab{}, (root / "B.json").string());
        CHECK(field(app, Tabs{}).size() == 2, "two real scene tabs open");
        change(app); auto recovery = autosave(app);
        invoke(app, RequestClose{}, field(app, Active{}));
        button(app, DrawClose{}, "Sekme kapatılsın mı?", "İptal");
        CHECK(field(app, Tabs{}).size() == 2 && field(app, Dirty{}), "close cancel retains tab and dirty changes");
        CHECK(GImGui->OpenPopupStack.empty() && fs::is_regular_file(recovery), "cancel closes popup and preserves recovery");
        CHECK(countFile(root / "B.json") == 1, "cancel never changes saved scene");

        invoke(app, RequestClose{}, field(app, Active{})); draw(app, DrawClose{});
        io.AddKeyEvent(ImGuiKey_Escape, true); draw(app, DrawClose{});
        io.AddKeyEvent(ImGuiKey_Escape, false); draw(app, DrawClose{});
        CHECK(GImGui->OpenPopupStack.empty() && field(app, Tabs{}).size() == 2 && field(app, Dirty{}), "Escape cancels tab closure safely");

        invoke(app, RequestClose{}, field(app, Active{}));
        button(app, DrawClose{}, "Sekme kapatılsın mı?", "Kaydet ve kapat");
        CHECK(field(app, Tabs{}).size() == 1 && !field(app, Dirty{}), "save-and-close returns to unchanged tab");
        CHECK(countFile(root / "B.json") == 2 && !fs::exists(recovery), "save-and-close commits edits and removes recovery");

        invoke(app, OpenTab{}, (root / "B.json").string()); change(app); recovery = autosave(app);
        invoke(app, RequestClose{}, field(app, Active{}));
        button(app, DrawClose{}, "Sekme kapatılsın mı?", "Kaydetmeden kapat");
        CHECK(field(app, Tabs{}).size() == 1 && !fs::exists(recovery), "discard closes only the requested tab and its recovery");
        CHECK(countFile(root / "B.json") == 2, "discard preserves previously saved file bytes");

        invoke(app, OpenTab{}, (root / "B.json").string()); change(app);
        fs::create_directories(root / "blocked.json"); field(app, Path{}) = (root / "blocked.json").string();
        invoke(app, RequestClose{}, field(app, Active{}));
        button(app, DrawClose{}, "Sekme kapatılsın mı?", "Kaydet ve kapat");
        CHECK(field(app, Tabs{}).size() == 2 && field(app, Dirty{}) && !GImGui->OpenPopupStack.empty(), "failed save vetoes close and preserves dirty document");
        button(app, DrawClose{}, "Sekme kapatılsın mı?", "İptal");
        field(app, Path{}) = (root / "B.json").string(); autosave(app);
        invoke(app, OpenTab{}, (root / "A.json").string()); change(app); autosave(app);
        CHECK(invoke(app, SaveAll{}), "save-all handles inactive dirty scene tabs");
        CHECK(countFile(root / "A.json") == 2 && countFile(root / "B.json") == 3 && !field(app, Dirty{}), "save-all commits both active and inactive scenes");

        change(app); recovery = autosave(app); field(app, Running{}) = true;
        invoke(app, RequestQuit{});
        button(app, DrawQuit{}, "Kaydedilmemiş Değişiklikler", "İptal");
        CHECK(field(app, Running{}) && !field(app, QuitRequested{}) && field(app, Dirty{}), "quit cancel keeps application and dirty scene alive");
        CHECK(fs::exists(recovery), "quit cancel preserves recovery");
        invoke(app, RequestQuit{});
        button(app, DrawQuit{}, "Kaydedilmemiş Değişiklikler", "Kaydet ve Çık");
        CHECK(!field(app, Running{}) && countFile(root / "A.json") == 3 && !fs::exists(recovery), "save-and-quit commits changes before stopping");

        change(app); recovery = autosave(app); field(app, Running{}) = true;
        invoke(app, RequestQuit{});
        button(app, DrawQuit{}, "Kaydedilmemiş Değişiklikler", "Kaydetmeden Çık");
        CHECK(!field(app, Running{}) && countFile(root / "A.json") == 3 && !fs::exists(recovery), "discard-and-quit preserves saved scene and clears recovery");
    }
    {
        EditorApp app; initialize(app, root);
        const std::size_t before = countFile(root / "A.json");
        change(app); auto recovery = autosave(app);
        fs::last_write_time(recovery, fs::last_write_time(root / "A.json") + std::chrono::seconds(2));
        invoke(app, OpenTab{}, (root / "B.json").string());
        invoke(app, OpenTab{}, (root / "A.json").string());
        // Explicitly simulate a fresh document loading the saved state.
        auto saved = std::make_shared<Scene>("saved"); SceneSerializer::deserialize(*saved, (root / "A.json").string());
        field(app, SceneData{}) = saved; field(app, Dirty{}) = false;
        invoke(app, CheckAutosave{});
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Geri yükle");
        CHECK(field(app, Dirty{}) && count(*field(app, SceneData{})) == before + 1, "restore loads newer autosave and marks it unsaved");
        CHECK(countFile(root / "A.json") == before && fs::exists(recovery), "restore alone preserves saved file and recovery");
        CHECK(invoke(app, Save{}) && countFile(root / "A.json") == before + 1 && !fs::exists(recovery), "explicit save commits recovered changes");

        change(app); recovery = autosave(app);
        fs::last_write_time(recovery, fs::last_write_time(root / "A.json") + std::chrono::seconds(2));
        saved = std::make_shared<Scene>("saved"); SceneSerializer::deserialize(*saved, (root / "A.json").string());
        field(app, SceneData{}) = saved; field(app, Dirty{}) = false;
        invoke(app, CheckAutosave{});
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Yok say");
        CHECK(!field(app, Dirty{}) && !fs::exists(recovery) && count(*saved) == before + 1, "ignore removes only recovery and retains saved content");

        fs::create_directories(recovery.parent_path()); FileUtil::writeFileAtomically(recovery, "{ corrupt recovery");
        fs::last_write_time(recovery, fs::last_write_time(root / "A.json") + std::chrono::seconds(2));
        invoke(app, CheckAutosave{});
        button(app, DrawRecovery{}, "Kaydedilmemiş değişiklikler", "Geri yükle");
        CHECK(!field(app, Dirty{}) && field(app, SceneData{}) == saved && fs::exists(recovery), "corrupt recovery cannot replace healthy scene or destroy evidence");
        CHECK(field(app, Status{}) == "Kurtarma kopyası okunamadı", "corrupt recovery reports failure");
    }
    {
        const auto source = root / "code.cpp";
        CHECK(FileUtil::writeFileAtomically(source, "int main() {}"), "diagnostic navigation fixture saved");
        CodeEditorPanel panel;
        panel.openFile(source.string());
        auto& docs = panel.*access(CodeDocs{});
        CHECK(docs.size() == 1, "code document opens for diagnostic navigation");
        if (!docs.empty()) {
            auto& doc = docs.front();
            (panel.*access(DiagnosticJump{}))(doc, 1);
            CHECK(doc.diagnosticCursor == -1, "empty diagnostics do not divide or change the cursor");
            panel.setFileDiagnostics(source.string(), {{30, 1, true, "third"}, {10, 1, true, "first"}, {20, 1, false, "second"}});
            (panel.*access(DiagnosticJump{}))(doc, 1);
            CHECK(doc.jumpLine == 10, "diagnostic navigation starts in source line order");
            (panel.*access(DiagnosticJump{}))(doc, -1);
            CHECK(doc.jumpLine == 30, "diagnostic navigation wraps backwards");
            doc.diagnosticCursor = 2; // line 20, sorted position 1
            (panel.*access(DiagnosticJump{}))(doc, std::numeric_limits<int>::max());
            CHECK(doc.jumpLine == 30, "large positive diagnostic steps never overflow signed arithmetic");
            doc.diagnosticCursor = 2;
            (panel.*access(DiagnosticJump{}))(doc, std::numeric_limits<int>::min());
            CHECK(doc.jumpLine == 30, "large negative diagnostic steps wrap safely");
        }
    }
    testSceneViews(root);
    testFreeDrag3D(root);
    testFirstScene(root / "FirstScene");
    testDeviceLostRecovery(root / "DeviceLost");
    testSceneDiskChanges(root / "SceneConflicts");
    testSceneReferenceEdits(root / "References");
    testSceneTextChanges(root / "SceneText");
    testModelDrop(root / "ModelDrop");
    testSheetEditing(root);
    testSaveAs(root);
    testCreationAndRecovery(root);
    testCodeEditing(root / "Editing");
    testTableEditing(root);
    testExportDialog(root);
    ImGui::DestroyContext();
    std::error_code ignored; fs::remove_all(root, ignored);
    return TestHarness::finish("Editor document dialogs");
}
