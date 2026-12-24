#!/usr/bin/env python3
"""Editörün dil kataloğu aracı (Editor/Lang/English.inc).

Komutlar:
  check            tr("...") ile sarılmış her metnin İngilizce karşılığı var mı
                   (CTest bunu çalıştırır; eksik varsa 1 ile çıkar)
  missing [OUT]    eksik anahtarları numaralı listeler (OUT verilirse oraya yazar)
  add LIST BATCH   LIST'teki numaralı anahtarlara BATCH'teki "N<TAB>English"
                   satırlarını eşleyip kataloğa ekler
  wrap FILE...     güvenli bağlamlardaki Türkçe arayüz metinlerini tr() ile sarar;
                   karar veremediklerini listeler (dosyayı değiştirir)
  unused           katalogda olup kaynakta geçmeyen anahtarlar

Anahtar, kaynaktaki dizgenin kaçış dizileriyle birlikte AYNEN yazılmış hâlidir
(yan yana dizgeler birleştirilir). Böylece katalog, derleyicinin göreceği
metinle birebir eşleşir.
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
CATALOG = os.path.join(ROOT, 'Editor', 'Lang', 'English.inc')

# Kaynakları taranan klasörler. Motor tarafında yalnız editörün gösterdiği
# metinleri tanımlayan dosyalar (bileşen adları, kategoriler).
SCAN_DIRS = ['Editor']
SCAN_FILES = ['Engine/Scene/Reflection/BuiltinComponents.cpp']
# Bu dosyalardaki dizgeler kullanıcıya yazılan kod/şablon metnidir.
SKIP_FILES = {
    'Editor/Content/ScriptTemplates.cpp',
    'Editor/App/Sweep.cpp',            # görsel doğrulama otomasyonu
    'Editor/Tools/CodeCompletion.cpp', # motor API'sinin belgeleri (Türkçe kalır)
    'Editor/UI/EditorLang.cpp',
}

# tr() dışında metni kendisi çeviren işlevler: bunlara verilen dizgeler de
# kataloğa girer (değerleri tablolardan ya da motor kaydından gelir).
SELF_TRANSLATING = {'tr', 'trKey'}

TURKISH = re.compile(r'[çğıöşüÇĞİÖŞÜ]')
WORD = re.compile(r'[A-Za-zçğıöşüÇĞİÖŞÜ]{2,}')


# ── Basit C++ belirteçleyici ───────────────────────────────────────────────────
class Tok:
    __slots__ = ('kind', 'text', 'start', 'end', 'line')

    def __init__(self, kind, text, start, end, line):
        self.kind, self.text, self.start, self.end, self.line = kind, text, start, end, line

    def __repr__(self):
        return f'{self.kind}:{self.text!r}'


def tokenize(src):
    toks = []
    i, n, line = 0, len(src), 1
    at_line_start = True
    while i < n:
        c = src[i]
        if c == '\n':
            line += 1
            i += 1
            at_line_start = True
            continue
        if c in ' \t\r\f\v':
            i += 1
            continue
        if c == '#' and at_line_start:            # önişlemci satırı (devamlarıyla)
            while i < n:
                if src[i] == '\\' and i + 1 < n and src[i + 1] == '\n':
                    i += 2
                    line += 1
                    continue
                if src[i] == '\n':
                    break
                i += 1
            continue
        at_line_start = False
        if src.startswith('//', i):
            while i < n and src[i] != '\n':
                i += 1
            continue
        if src.startswith('/*', i):
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            line += src.count('\n', i, j)
            i = j
            continue
        m = re.match(r'(u8|u|U|L)?R"([^()\\ ]{0,16})\(', src[i:i + 24])
        if m:                                       # ham dizge
            delim = ')' + m.group(2) + '"'
            j = src.find(delim, i + m.end())
            j = n if j < 0 else j + len(delim)
            line += src.count('\n', i, j)
            toks.append(Tok('raw', src[i:j], i, j, line))
            i = j
            continue
        m = re.match(r'(u8|u|U|L)?"', src[i:i + 3])
        if m:
            j = i + m.end()
            while j < n and src[j] != '"':
                j += 2 if src[j] == '\\' else 1
            toks.append(Tok('str', src[i + m.end():j], i, j + 1, line))
            i = j + 1
            continue
        if c == "'" and not (i > 0 and (src[i - 1].isalnum())):   # karakter (1'000 değil)
            j = i + 1
            while j < n and src[j] != "'":
                j += 2 if src[j] == '\\' else 1
            toks.append(Tok('chr', src[i:j + 1], i, j + 1, line))
            i = j + 1
            continue
        m = re.match(r'[A-Za-z_][A-Za-z0-9_]*', src[i:i + 64])
        if m:
            toks.append(Tok('id', m.group(0), i, i + m.end(), line))
            i += m.end()
            continue
        m = re.match(r'\d[\w.\']*', src[i:i + 64])
        if m:
            toks.append(Tok('num', m.group(0), i, i + m.end(), line))
            i += m.end()
            continue
        for p in ('->', '::', '==', '!=', '<<', '>>', '&&', '||', '+=', '<=', '>='):
            if src.startswith(p, i):
                toks.append(Tok('p', p, i, i + len(p), line))
                i += len(p)
                break
        else:
            toks.append(Tok('p', c, i, i + 1, line))
            i += 1
    return toks


class Literal:
    """Yan yana dizgelerden oluşan tek bir metin ve bağlamı."""

    def __init__(self, toks, first, last):
        self.first, self.last = first, last
        self.start, self.end = toks[first].start, toks[last].end
        self.key = ''.join(t.text for t in toks[first:last + 1])
        self.line = toks[first].line
        self.callee = ''        # en içteki çağrının adı (ImGui::Text, Property...)
        self.arg = -1
        self.calls = []         # dıştan içe bütün çağrılar
        self.table = False      # süslü ayraçlı bir ilk değer listesinde
        self.static = False     # program başında bir kez kurulan değer
        self.prev = None
        self.next = None
        self.stmt = ''


def qualified_name(toks, k):
    """toks[k] bir '(' ise ondan önceki adı (A::b, x.f, p->g) döndürür."""
    j = k - 1
    if j >= 0 and toks[j].text == '>':           # f<T>( — şablonu atla
        depth = 0
        while j >= 0:
            if toks[j].text == '>':
                depth += 1
            elif toks[j].text == '<':
                depth -= 1
                if depth == 0:
                    j -= 1
                    break
            j -= 1
    parts = []
    while j >= 0 and toks[j].kind == 'id':
        parts.insert(0, toks[j].text)
        if j - 1 >= 0 and toks[j - 1].text in ('::', '.', '->'):
            parts.insert(0, toks[j - 1].text)
            j -= 2
        else:
            break
    return ''.join(parts).lstrip('.').lstrip('->')


def analyse(src):
    toks = tokenize(src)
    lits = []
    stack = []      # (açılış, indeks, ad, argüman sayısı, tür)
    stmt_start = 0
    i = 0
    while i < len(toks):
        t = toks[i]
        if t.kind == 'str':
            j = i
            while j + 1 < len(toks) and toks[j + 1].kind == 'str':
                j += 1
            L = Literal(toks, i, j)
            L.prev = toks[i - 1] if i > 0 else None
            L.next = toks[j + 1] if j + 1 < len(toks) else None
            braces = [s for s in stack if s[0] == '{']
            inner_code = None
            for s in reversed(braces):
                if s[4] == 'init':
                    L.table = True
                    continue
                inner_code = s
                break
            if inner_code is None or inner_code[4] in ('ns', 'class'):
                L.static = True
            st = ' '.join(x.text for x in toks[stmt_start:i])
            L.stmt = st
            if re.match(r'^(static|constexpr|inline\s+constexpr|thread_local)\b', st):
                L.static = True
            # en içteki çağrı: son '{' den sonra açılmış '('
            calls = []
            for s in stack:
                if s[0] == '{':
                    calls = []
                elif s[0] == '(':
                    calls.append(s)
            L.calls = [c[2] for c in calls]
            if calls:
                L.callee, L.arg = calls[-1][2], calls[-1][3]
            lits.append(L)
            i = j + 1
            continue
        if t.text == '(' or t.text == '[':
            stack.append((t.text, i, qualified_name(toks, i) if t.text == '(' else '', 0, ''))
        elif t.text == '{':
            prev = toks[i - 1] if i > 0 else None
            kind = 'code'
            stmt = [x.text for x in toks[stmt_start:i]]
            if prev is None:
                kind = 'code'
            elif 'namespace' in stmt[:3] or (stmt[:2] == ['extern', '"C"']):
                kind = 'ns'
            elif any(k in stmt for k in ('class', 'struct', 'union', 'enum')) and '(' not in stmt and '=' not in stmt:
                kind = 'class'
            elif prev.text in ('=', '(', ',', '{', 'return', '[', '<<', '?', ':') or prev.kind in ('id',) and prev.text not in (
                    'else', 'do', 'try', 'const', 'override', 'noexcept', 'mutable', 'final') or prev.text in ('>', ']'):
                kind = 'init'
            stack.append(('{', i, '', 0, kind))
            if kind != 'init':
                stmt_start = i + 1
        elif t.text in (')', ']', '}'):
            popped = stack.pop() if stack else None
            if t.text == '}' and not (popped and popped[4] == 'init'):
                stmt_start = i + 1
        elif t.text == ',':
            if stack:
                o, k, name, argc, kind = stack[-1]
                stack[-1] = (o, k, name, argc + 1, kind)
                if o == '{' and kind != 'init':
                    pass
        elif t.text == ';':
            if not stack or stack[-1][0] == '{':
                stmt_start = i + 1
        i += 1
    return toks, lits


# ── Hangi metin arayüz metnidir? ───────────────────────────────────────────────
def unescape_len(key):
    return len(re.sub(r'\\.', 'x', key))


def is_natural(key):
    if not key or key.startswith('##'):
        return False
    label = key.split('##')[0]
    if not WORD.search(label):
        return False
    if re.fullmatch(r'[a-z0-9_.\-/:*?%]+', label):          # anahtar, yol, uzantı
        return False
    if re.fullmatch(r'[\w.\-]+\.(png|json|wav|ogg|mp3|ttf|otf|cpp|h|glsl|metal|shader|csv|txt|md|ini|dylib|dll|so|exe|app|zip|iss|plist|icns|ico)', label):
        return False
    if re.search(r'#include|::|\(\);|\{\s*$|^\s*//', label):
        return False
    if re.fullmatch(r'(%[-+ #0]*\d*(\.\d+)?[a-zA-Z]+|[\s\W\d])*', label):   # yalnız biçim
        return False
    if TURKISH.search(label):
        return True
    if ' ' in label.strip():
        return True
    if re.fullmatch(r'[A-ZÇĞİÖŞÜ][a-zçğıöşü]+', label):    # "Renk", "Kamera"
        return True
    return False


LOG_CALLS = re.compile(r'^(LOG_\w+|CROWENGINE_LOG\w*)$')
# Kimlik, anahtar ya da yol bekleyen çağrılar: metin çevrilirse bulunamaz.
ID_CALLS = {
    'getenv', 'std::getenv', 'strcmp', 'std::strcmp', 'strncmp', 'std::strncmp', 'strstr', 'std::strstr',
    'find', 'rfind', 'starts_with', 'ends_with', 'compare', 'value', 'contains', 'count', 'at', 'erase',
    'ImGui::Begin', 'Begin', 'EditorUI::BeginPanel', 'BeginPanel', 'ImGui::BeginChild', 'BeginChild',
    'ImGui::PushID', 'PushID', 'ImGui::GetID', 'GetID', 'ImGui::FindWindowByName', 'FindWindowByName',
    'ImGui::SetWindowFocus', 'SetWindowFocus', 'selectTab', 'ImGui::DockBuilderDockWindow',
    'DockBuilderDockWindow', 'ImGui::BeginTable', 'BeginTable', 'ImGui::InvisibleButton', 'InvisibleButton',
    'static_assert', 'assert', 'IM_ASSERT', 'std::runtime_error', 'runtime_error',
    'std::filesystem::path', 'fs::path', 'path', 'u8path', 'std::filesystem::u8path', 'fs::u8path',
    'replace_extension', 'json::parse', 'nlohmann::json::parse', 'menuItem', 'run', 'shortcut',
    'ImGui::SetDragDropPayload', 'SetDragDropPayload', 'ImGui::AcceptDragDropPayload', 'AcceptDragDropPayload',
    'setenv', 'system', 'popen', 'SDL_SetHint', 'ImGui::TableSetupScrollFreeze',
    'Workspace::regionOf', 'panelWillDraw', 'isWindowFocused', 'focusWindow',
    'panelShown', 'focus', 'make_shared', 'writeFileAtomically', 'readLines', 'findLine', 'directory_iterator',
    'exists', 'create_directories', 'readPlistValue', 'ImHashStr', 'scene', 'push_back', 'is_regular_file',
    'node', 'makeIcns', 'write', 'lexically_relative', 'CalcTextSizeA', 'makeSymbol', 'copy_file',
    'search', 'create', 'remove', 'rename', 'open', 'load', 'save', 'get', 'set',
}
# Bir kez kaydedilen, gösterildiği yerde çevrilen metinler (eylem kaydı vb.).
DATA_CALLS = {'menu', 'add', 'describe', 'category', 'keywords', 'animatable'}
# Metni gösteren çağrılar (ImGui ve editörün kendi bileşenleri).
UI_CALLS = {
    'ImGui::Text', 'ImGui::TextUnformatted', 'ImGui::TextDisabled', 'ImGui::TextWrapped', 'ImGui::TextColored',
    'ImGui::BulletText', 'ImGui::LabelText', 'ImGui::SeparatorText', 'ImGui::SetTooltip', 'ImGui::SetItemTooltip',
    'ImGui::Button', 'ImGui::SmallButton', 'ImGui::Checkbox', 'ImGui::RadioButton', 'ImGui::MenuItem',
    'ImGui::BeginMenu', 'ImGui::Selectable', 'ImGui::CollapsingHeader', 'ImGui::TreeNode', 'ImGui::TreeNodeEx',
    'ImGui::BeginCombo', 'ImGui::Combo', 'ImGui::InputText', 'ImGui::InputTextWithHint', 'ImGui::InputTextMultiline',
    'ImGui::InputFloat', 'ImGui::InputInt', 'ImGui::DragFloat', 'ImGui::DragFloat2', 'ImGui::DragInt',
    'ImGui::SliderFloat', 'ImGui::SliderInt', 'ImGui::SliderAngle', 'ImGui::ColorEdit3', 'ImGui::ColorEdit4',
    'ImGui::TableSetupColumn', 'ImGui::BeginTabItem', 'ImGui::TextLink', 'ImGui::TextLinkOpenURL',
    'ImGui::OpenPopup', 'ImGui::BeginPopup', 'ImGui::BeginPopupModal', 'ImGui::IsPopupOpen',
    'ImGui::BeginPopupContextItem', 'ImGui::BeginPopupContextWindow', 'ImGui::BeginPopupContextVoid',
    'ImGui::BeginItemTooltip', 'ImGui::ProgressBar', 'ImGui::DragFloatRange2', 'ImGui::DragIntRange2',
    'TextDisabled', 'TextWrapped', 'SetTooltip', 'Button', 'Selectable', 'MenuItem', 'BeginMenu', 'Checkbox',
    'Property', 'MenuSection', 'Caption', 'Badge', 'EmptyState', 'ToolButton', 'FilledButton', 'ActivityButton',
    'ToggleChip', 'Switch', 'SectionHeader', 'ComponentHeader', 'BeginIconMenu', 'MenuSearchBox', 'DropdownArrow',
    'RowTrailingText', 'AssetField', 'SliderFloat', 'SliderInt', 'BeginCombo', 'Segmented', 'IconSegmented',
    'ToolStrip', 'HelpMarker', 'hint', 'tip', 'Hint', 'Tip', 'sectionTitle', 'SectionTitle', 'pageHeader',
    'card', 'Card', 'settingRow', 'row', 'Row', 'field', 'Field', 'label', 'Label', 'note', 'Note',
    'AddText', 'dl->AddText', 'drawList->AddText', 'CalcTextSize', 'ImGui::CalcTextSize', 'warn', 'Warn',
    'setStatus', 'status', 'notify', 'toast', 'Toast', 'confirm', 'Confirm', 'error', 'Error',
    'EmptyState', 'progress', 'beginCard', 'snprintf', 'alignCombo', 'fail', 'emptyState', 'reportError',
    'drawHierarchyEmptyState', 'icon', 'centered', 'accentButton', 'AccentButton', 'action', 'chooseFolder',
    'chooseFile', 'saveFile', 'grid', 'metric', 'refuseRestricted', 'drawEmptyState', 'drawPill', 'section',
    'toggle', 'setMessage', 'DragVec2', 'DragInt2', 'axisRow', 'uniqueName', 'placed', 'createEntity',
    'DragFloat', 'DragInt', 'InputFloat', 'ColorEdit4', 'TreeNode', 'TableSetupColumn', 'BeginTabItem',
    'TextColored', 'BulletText', 'SeparatorText', 'SetItemTooltip', 'SmallButton', 'RadioButton',
    'OpenPopup', 'BeginPopup', 'BeginPopupModal', 'IsPopupOpen', 'BeginPopupContextItem', 'Text',
    'TextUnformatted', 'CollapsingHeader', 'TextLink', 'InputTextWithHint',
}
UI_ASSIGN = re.compile(r'(\bm_status|\bstatus|\berror|\berr|\bmessage|\bmsg|\bm_message|\bm_error|\bm_title|\btitle|'
                       r'\bm_hint|\bhint|\blabel|\btooltip|\bm_lastError|\breason|\bdetail|\bm_detail|\bwhy|'
                       r'\bm_notice|\bnotice|\bm_banner|\btext|\bm_text|\bcaption|\bsummary|\bm_summary)\s*\+?=$')


# Arayüz metni gibi görünen ama kimlik/veri olan metinler (çevrilmez).
NEVER = {
    'In file included from ', 'lldb -p ', 'gdb -p ', 'vsjitdebugger.exe -p ', 'fatal error', 'fatal error:',
    'Undefined symbols', 'Creating library', ': error ', 'error LNK', 'One Dark', 'Dracula', 'Monokai',
    'Solarized Dark', 'Nord', 'Gruvbox Dark', 'GitHub Light', 'Solarized Light', 'Metal', 'Türkçe', 'English',
    'Deutsch', 'Français', 'Yeni', 'CrowEngine Projeleri', 'Editor', 'Aa',
    # Araç çıktısı ve komut satırları (derleyici tanılaması, PlistBuddy, curl, VS kurulumu)
    'Print :', ': fatal error', ': error', ': warning', ': note', 'Delete',
    '    <key>NSHighResolutionCapable</key>\\n    <true/>\\n',
    '    <key>NSSupportsAutomaticGraphicsSwitching</key>\\n    <true/>\\n',
    '--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended',
    'Accept: application/vnd.github+json', 'User-Agent: CrowEngine',
    # Font adları (özel adlar)
    'JetBrains Mono', 'Fira Code', 'Cascadia Code', 'Cascadia Mono', 'Source Code Pro', 'IBM Plex Mono',
    'VT323 (DEC terminal)', 'PxPlus IBM VGA (DOS)', 'Fixedsys Excelsior', 'Hack', 'Inconsolata',
    'Roboto Mono', 'Ubuntu Mono', 'Menlo', 'SF Mono', 'Monaco', 'Courier', 'Consolas', 'Courier New',
    'Lucida Console', 'DejaVu Sans Mono', 'Liberation Mono', 'Noto Sans Mono',
}
# Gözden geçirilip arayüz metni olduğuna karar verilen çağrılar.
WRAP_REVIEWED = {'count', 'push_back', 'search', 'std::string', 'drawPathPopup', 'componentCard'}
REVIEW_SKIP_FILES = {'Editor/Tools/CodeCompletion.cpp', 'Editor/App/EditorAppActions.cpp'}


def classify(L, rel=''):
    """'wrap', 'skip' ya da gözden geçirme etiketi döndürür."""
    if not is_natural(L.key) or L.key in NEVER:
        return 'skip'
    if L.key.startswith('<') or L.key.startswith('#') or '\\"' in L.key and '{' in L.key:
        return 'skip'
    if any(LOG_CALLS.match(c.split('::')[-1]) for c in L.calls):
        return 'skip'
    if L.prev is not None and L.prev.text == 'tr' or L.callee in SELF_TRANSLATING and L.arg == 0:
        return 'done'
    if L.callee in SELF_TRANSLATING:
        return 'done'
    if L.prev is not None and L.prev.text in ('==', '!=', 'case'):
        return 'review:compare'
    if L.next is not None and L.next.text in ('==', '!='):
        return 'review:compare'
    if L.static:
        return 'table'
    if L.table:
        return 'table'
    short = re.split(r'::|->|\.', L.callee)[-1] if L.callee else ''
    if L.callee in DATA_CALLS or short in DATA_CALLS:
        return 'table'
    if L.callee in ID_CALLS or short in ID_CALLS:
        return 'review:id'
    if L.callee in UI_CALLS or short in UI_CALLS:
        return 'wrap'
    if L.callee and L.callee.startswith('ImGui::'):
        return 'wrap'
    stmt = L.stmt.strip()
    if not L.calls and UI_ASSIGN.search(stmt):
        return 'wrap'
    if not L.calls and re.search(r'\breturn$', stmt):
        return 'review:return'
    return 'review:other'


def decide(L, rel):
    """wrap komutunun kararı: gözden geçirilmiş kurallarla."""
    c = classify(L, rel)
    if c in ('wrap', 'skip', 'done', 'table'):
        return c
    if rel in REVIEW_SKIP_FILES:
        return 'skip'
    stmt = L.stmt.strip()
    if c == 'review:compare':
        return 'skip'
    if L.prev is not None and L.prev.text == '/':          # yol birleştirme
        return 'skip'
    if re.search(r'm_focusRequest\s*=$', stmt):
        return 'skip'
    short = re.split(r'::|->|\.', L.callee)[-1] if L.callee else ''
    if c == 'review:id':
        if short in ('count', 'push_back') and rel.endswith(('HistoryLabel.cpp', 'AssetRefactor.cpp', 'AtlasBuilder.cpp')):
            return 'wrap'
        if short == 'search' and 'a.search' in L.callee or L.callee == 'a.search':
            return 'wrap'
        return 'skip'
    if c == 'review:return':
        return 'wrap'
    if c == 'review:other':
        return 'wrap'
    return 'skip'


# ── Katalog ─────────────────────────────────────────────────────────────────────
def read_catalog():
    if not os.path.exists(CATALOG):
        return {}
    src = open(CATALOG, encoding='utf-8').read()
    toks = tokenize(src)
    out = {}
    strs = []
    i = 0
    while i < len(toks):
        t = toks[i]
        if t.text == '{':
            strs = []
        elif t.kind == 'str':
            j = i
            parts = []
            while j < len(toks) and toks[j].kind == 'str':
                parts.append(toks[j].text)
                j += 1
            strs.append(''.join(parts))
            i = j
            continue
        elif t.text == '}':
            if len(strs) == 2:
                out[strs[0]] = strs[1]
        i += 1
    return out


def source_files():
    files = []
    for d in SCAN_DIRS:
        for base, _, names in os.walk(os.path.join(ROOT, d)):
            for nm in names:
                if nm.endswith(('.cpp', '.h', '.mm', '.inc')):
                    # Proje kökü göreli, '/' ayraçlı (Windows'ta da): atlama
                    # listeleri ve Editor/Lang/ dışlaması bu biçimle karşılaştırır.
                    rel = os.path.relpath(os.path.join(base, nm), ROOT).replace(os.sep, '/')
                    if rel not in SKIP_FILES and not rel.startswith('Editor/Lang/'):
                        files.append(rel)
    files += [f for f in SCAN_FILES if os.path.exists(os.path.join(ROOT, f))]
    return sorted(files)


def needed_keys():
    """Kataloğda olması gereken anahtarlar: tr()'ye ve kendini çeviren
    işlevlere verilenler, ayrıca 'table' sınıfındaki arayüz metinleri."""
    keys = {}
    for rel in source_files():
        src = open(os.path.join(ROOT, rel), encoding='utf-8').read()
        _, lits = analyse(src)
        for L in lits:
            # tr() doğrudan kullanıcı metnidir. 'Denetleniyor…', 'tam' ve
            # sayaç ekleri gibi Türkçeye özgü harf taşımayan anahtarlar da dahil.
            if not is_natural(L.key) and not (L.callee == 'tr' and L.key):
                continue
            if (L.key in NEVER and L.callee != 'tr') or 'Legacy' in L.stmt:
                continue
            # "Etiket##kimlik": tr() yalnız etiketi arar (EditorLang::tr).
            key = L.key.split('##')[0] if '##' in L.key[1:] else L.key
            short = re.split(r'::|->|\.', L.callee)[-1] if L.callee else ''
            if rel in SCAN_FILES:
                # Motor kaydından yalnız editörün gösterdikleri: bileşen menüsü
                # (kategori, ad) ve canlandırılabilir alanların adları.
                if (short == 'menu' and L.arg in (0, 1)) or (short == 'animatable' and L.arg == 0):
                    keys.setdefault(key, f'{rel}:{L.line}')
                continue
            if L.callee in SELF_TRANSLATING or L.table or L.static:
                keys.setdefault(key, f'{rel}:{L.line}')
    # Editör eylemleri: başlık ve kısa menü etiketi EditorAction::displayTitle /
    # displayLabel ile ekranda çevrilir (EditorAppActions.cpp).
    rel = 'Editor/App/EditorAppActions.cpp'
    src = open(os.path.join(ROOT, rel), encoding='utf-8').read()
    for m in re.finditer(r'add\(\{\s*"[^"]+",\s*"((?:[^"\\]|\\.)*)"|\.menu\("((?:[^"\\]|\\.)*)"', src):
        key = m.group(1) or m.group(2)
        line = src.count('\n', 0, m.start()) + 1
        keys.setdefault(key, f'{rel}:{line}')
    # Girdi bağlantılarının adları (InputMap::describe; Ayarlar > Girdi çevirir).
    rel = 'Engine/Platform/InputMap.cpp'
    src = open(os.path.join(ROOT, rel), encoding='utf-8').read()
    for m in re.finditer(r'return "((?:[^"\\]|\\.)*)";', src):
        key = m.group(1)
        if is_natural(key) and (TURKISH.search(key) or re.search(r'\b(Sol|Orta|Fare|Eksen)\b', key)):
            keys.setdefault(key, f'{rel}:{src.count(chr(10), 0, m.start()) + 1}')
    # Animasyon panelindeki özel izlerin adları ve grupları (motor tablosu).
    rel = 'Engine/Systems/AnimationSystem.cpp'
    src = open(os.path.join(ROOT, rel), encoding='utf-8').read()
    for m in re.finditer(r'push_back\(\{\s*"[^"]+",\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"', src):
        line = src.count('\n', 0, m.start()) + 1
        for key in m.groups():
            keys.setdefault(key, f'{rel}:{line}')
    return keys


def cmd_check():
    cat = read_catalog()
    need = needed_keys()
    missing = [k for k in need if k not in cat]
    if missing:
        print(f'{len(missing)} metnin İngilizce karşılığı yok (Editor/Lang/English.inc):')
        for k in missing[:40]:
            print(f'  {need[k]}: "{k}"')
        return 1
    # printf biçimleri (%s, %.1f, %zu...) iki dilde aynı sırada olmalı: yoksa
    # snprintf/ImGui::Text yanlış türde argüman okur.
    spec = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcsp%]')
    def args(text):   # %% argüman almaz; yüzde işareti dile göre yer değiştirir
        return [x for x in spec.findall(text) if x != '%%']
    wrong = [(k, v) for k, v in cat.items() if args(k) != args(v)]
    if wrong:
        print(f'{len(wrong)} çeviride printf biçimleri kaynakla uyuşmuyor:')
        for k, v in wrong[:20]:
            print(f'  "{k}" → "{v}"')
        return 1
    print(f'Katalog tam: {len(cat)} girdi, {len(need)} gerekli anahtar.')
    return 0


def cmd_missing(out=None):
    cat = read_catalog()
    need = needed_keys()
    missing = [k for k in need if k not in cat]
    lines = [f'{n}\t{need[k]}\t{k}' for n, k in enumerate(missing, 1)]
    text = '\n'.join(lines) + ('\n' if lines else '')
    if out:
        open(out, 'w', encoding='utf-8').write(text)
        print(f'{len(missing)} eksik → {out}')
    else:
        sys.stdout.write(text)
    return 0


def cmd_add(listfile, batch):
    rows = {}
    for ln in open(listfile, encoding='utf-8'):
        ln = ln.rstrip('\n')
        if not ln:
            continue
        n, where, key = ln.split('\t', 2)
        rows[int(n)] = key
    cat = read_catalog()
    added = []
    for ln in open(batch, encoding='utf-8'):
        ln = ln.rstrip('\n')
        if not ln.strip() or ln.startswith('#'):
            continue
        n, en = ln.split('\t', 1)
        key = rows[int(n)]
        if key in cat:
            continue
        cat[key] = en
        added.append((key, en))
    with open(CATALOG, 'a', encoding='utf-8') as f:
        for key, en in added:
            f.write('{ "%s", "%s" },\n' % (key, en.replace('"', '\\"') if '\\"' not in en else en))
    print(f'{len(added)} girdi eklendi.')
    return 0


def cmd_wrap(files):
    report = []
    for rel in files:
        path = os.path.join(ROOT, rel)
        src = open(path, encoding='utf-8').read()
        _, lits = analyse(src)
        edits = []
        for L in lits:
            c = decide(L, rel)
            if c == 'wrap':
                edits.append(L)
            elif c == 'table':
                ctx = src[max(0, L.start - 50):L.start].split('\n')[-1].strip()
                report.append(f'{c}\t{rel}:{L.line}\t{L.callee or "-"}\t{ctx[-50:]}\t"{L.key[:70]}"')
        if not edits:
            continue
        out = src
        for L in sorted(edits, key=lambda x: -x.start):
            out = out[:L.start] + 'tr(' + out[L.start:L.end] + ')' + out[L.end:]
        if '#include "Editor/UI/EditorLang.h"' not in out:
            incs = list(re.finditer(r'^#include .*$', out, re.M))
            if incs:
                pos = incs[0].end()
                out = out[:pos] + '\n#include "Editor/UI/EditorLang.h"' + out[pos:]
        open(path, 'w', encoding='utf-8').write(out)
        print(f'{rel}: {len(edits)} metin sarıldı')
    sys.stdout.write('\n'.join(report) + ('\n' if report else ''))
    return 0


def cmd_unused(prune=False):
    """Kaynakta artık geçmeyen katalog girdileri; prune ile dosyadan silinir."""
    cat = read_catalog()
    needed = needed_keys()
    stale = [k for k in cat if k not in needed]
    for k in stale:
        print(k)
    if prune and stale:
        drop = {'{ "%s", ' % k for k in stale}
        lines = open(CATALOG, encoding='utf-8').read().split('\n')
        kept = [ln for ln in lines if not any(ln.startswith(d) for d in drop)]
        open(CATALOG, 'w', encoding='utf-8').write('\n'.join(kept))
        print(f'{len(stale)} girdi silindi.')
    return 0


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    cmd = argv[1]
    if cmd == 'check':
        return cmd_check()
    if cmd == 'missing':
        return cmd_missing(argv[2] if len(argv) > 2 else None)
    if cmd == 'add':
        return cmd_add(argv[2], argv[3])
    if cmd == 'wrap':
        return cmd_wrap(argv[2:])
    if cmd == 'unused':
        return cmd_unused(prune='--prune' in argv)
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
