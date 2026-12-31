#include "DialogFiles.h"
#include "ControlLayout.h"

#include "Button.h"
#include "Desktop.h"
#include "Scroller.h"
#include "Window.h"

#include <jet/Resource.h>
#include <cstring>

namespace Jet::UI {
namespace {

constexpr KeyboardEvent escapeDown{0x10080};
const PString kOnOpen("OnOpen"), kOnSelect("OnSelect"), kOnOk("OnOk");
const PString kOnUpdate("OnUpdate"), kOnClick("OnClick"), kOnClose("OnClose"), kDoClose("DoClose");

}  // namespace

DialogFiles::DialogFiles() = default;
DialogFiles::~DialogFiles() = default;

const PString& __cdecl DialogFiles::GetFullFileName() const { return fullFileName; }
const PString& __cdecl DialogFiles::GetFileName() const { return fileName; }
const PString& __cdecl DialogFiles::GetDirectory() const { return directory; }

void __cdecl DialogFiles::SetDirectory(const PString& database)
{
    databaseName = database;
    directory = PString("");
    defaultDirectory = PString("");
    static_cast<Value*>(GetControl(PString("Dir")))->SetValueString(directory);
}

void __cdecl DialogFiles::SetWildcards(const PString& masks)
{
    wildcards = masks;
    static_cast<Value*>(GetControl(PString("Wildcards")))->SetValueString(wildcards);
}

void __cdecl DialogFiles::SetFileName(const PString& value)
{
    fileName = value;
    static_cast<Value*>(GetControl(PString("Filename")))->SetValueString(value);
}

void __cdecl DialogFiles::RefreshFiles()
{
    const PString masks = dynamic_cast<Value*>(GetControl(PString("Wildcards")))->GetValue();
    File::Path pattern(masks.Text());
    auto* list = dynamic_cast<Scroller*>(GetControl(PString("List")));
    list->DeleteAll();
    if (auto* db = ResourceDatabase::FindDatabase(databaseName)) {
        ResourceDatabase::Find find;
        auto scan = [&](const char* mask, bool stripExtension) {
            File::Path search(directory.Text());
            search.AddPath(mask);
            if (!find.Open(search.text, db)) return;
            do {
                const auto& entry = find.GetEntry();
                File::Path path(entry.name);
                if (entry.attrib & 0x10) {
                    if (stripExtension) continue;
                    path.DelPath();
                    path.AddPath("");
                    if (path == "./" || path == "../") continue;
                    list->AddItemFast(GetDesktop()->GetFileType(path.text, nullptr, 1));
                } else {
                    if (stripExtension) path.SetExt(nullptr);
                    if (!path.IsMatch(pattern.text, nullptr)) continue;
                    path.DelPath();
                    File::Path ext(path.text);
                    ext.DelFileName();
                    list->AddItemFast(GetDesktop()->GetFileType(path.text, ext.text, 0));
                }
            } while (find.Next());
        };
        scan("*", false);
        find.Close();
        scan("*.*.txt", true);
        find.Close();
        scan("*.*.alias", true);
    }
    list->Sort(true, true);
}

bool __cdecl DialogFiles::Init()
{
    auto bind = [&](const char* control, const PString& event, CallCpp<DialogFiles>::Method method) {
        GetControl(PString(control))->SetCallback(event, CallBack(this, method));
    };
    bind("Wildcards", kOnUpdate, &DialogFiles::OnWildcardsUpdate);
    bind("Dir", kOnUpdate, &DialogFiles::OnDirectoryUpdate);
    bind("List", kOnSelect, &DialogFiles::OnListSelect);
    bind("List", PString("OnDoubleClickSelect"), &DialogFiles::OnListDoubleClickSelect);
    bind("UpPath", kOnClick, &DialogFiles::OnUpPathClick);
    bind("DefPath", kOnClick, &DialogFiles::OnDefPathClick);
    bind("Open", kOnClick, &DialogFiles::OnOpenClick);
    bind("Cancel", kOnClick, &DialogFiles::OnCancelClick);
    bind("Filename", kOnUpdate, &DialogFiles::OnOpenClick);
    bind("Filename", PString("OnEscape"), &DialogFiles::OnCancelClick);
    bind("Window", kOnClose, &DialogFiles::OnCancelClick);
    static_cast<Value*>(GetControl(PString("Filename")))->SetValueString(PString());
    GetDesktop()->SetKeyFocus(GetControl(PString("Filename")));
    BindKey(escapeDown, CallBack(this, &DialogFiles::OnCancelClick));
    SetEvents(true);
    return Dialog::Init();
}

void __cdecl DialogFiles::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kOnOpen) onOpen = callback;
    else if (key == kOnSelect) onSelect = callback;
    else Dialog::SetCallback(key, callback);
}

void __cdecl DialogFiles::OnWildcardsUpdate()
{
    editedWildcards = static_cast<Value*>(GetControl(PString("Wildcards")))->GetValue();
    RefreshFiles();
}

void __cdecl DialogFiles::OnDirectoryUpdate()
{
    editedDirectory = static_cast<Value*>(GetControl(PString("Dir")))->GetValue();
    directory = editedDirectory;
    RefreshFiles();
}

void __cdecl DialogFiles::OnDefPathClick()
{
    directory = defaultDirectory;
    static_cast<Value*>(GetControl(PString("Dir")))->SetValueString(directory);
    RefreshFiles();
}

void __cdecl DialogFiles::OnUpPathClick()
{
    File::Path path(directory.Text());
    path.PrevDir();
    directory = PString(path.text);
    static_cast<Value*>(GetControl(PString("Dir")))->SetValueString(directory);
    RefreshFiles();
}

void __cdecl DialogFiles::OnOpenClick()
{
    auto* edit = static_cast<Value*>(GetControl(PString("Filename")));
    fileName = edit->GetValue();
    auto* db = ResourceDatabase::FindDatabase(databaseName);
    if (!fileName.Length()) return;
    File::Path path(directory.Text());
    if (PString::Cache()->Find(fileName.node, '/', 0) != -1) {
        path.AddPath(fileName.Text());
        if (db && db->Exists(PString(path.text))) {
            directory = PString(path.text);
            static_cast<Value*>(GetControl(PString("Dir")))->SetValueString(directory);
            RefreshFiles();
        }
        edit->SetValueString(PString(""));
        GetDesktop()->SetKeyFocus(edit);
    } else {
        path.AddPath(fileName.Text(), fileName.Length());
        fullFileName = PString(path.text);
        onOpen();
    }
}

void __cdecl DialogFiles::OnCancelClick() { DoClose(); }

void __cdecl DialogFiles::OnListSelect()
{
    fileName = static_cast<Value*>(GetControl(PString("List")))->GetValue();
    static_cast<Value*>(GetControl(PString("Filename")))->SetValueString(fileName);
    onSelect();
}

void __cdecl DialogFiles::OnListDoubleClickSelect()
{
    OnListSelect();
    OnOpenClick();
}

DialogOpenFile::DialogOpenFile() = default;
DialogOpenFile::~DialogOpenFile() = default;

void __cdecl DialogOpenFile::SetUseFullPath(bool enabled) { useFullPath = enabled; }
bool __cdecl DialogOpenFile::IsUseFullPath() const { return useFullPath; }

void __cdecl DialogOpenFile::SetDefaults()
{
    SetEditable(false);
    auto* window = new Window;
    window->SetDefaults();
    window->ResizeTo(Size{350, 385});
    window->SetCaption(PString("Open"));
    window->SetName(PString("Window"));
    window->SetCallback(kOnClose, GetCallback(kDoClose));
    Add(window);

    auto add = [window](Region* control) {
        window->AddControl(control);
        control->SetRelative();
    };
    auto* root = NewButton();
    root->SetDefaults();
    root->ResizeTo(Size{20, 20});
    root->MoveTo(Point{290, 5});
    root->SetValue("/");
    root->SetName(PString("RootDirButton"));
    add(root);

    auto* up = NewButton();
    up->SetDefaults();
    up->ResizeTo(Size{20, 20});
    up->MoveTo(Point{313, 5});
    up->SetName(PString("UpDirButton"));
    up->SetValue("^");
    add(up);

    pathEdit = NewStatic();
    pathEdit->SetDefaults();
    pathEdit->SetName(PString("PathEdit"));
    pathEdit->ResizeTo(Size{280, 20});
    pathEdit->MoveTo(Point{5, 5});
    add(pathEdit);

    list = new Scroller;
    list->SetDefaults();
    list->ResizeTo(Size{325, 250});
    list->MoveTo(Point{5, 30});
    list->SetName(PString("List"));
    add(list);

    auto* fileLabel = NewStatic();
    fileLabel->SetDefaults();
    fileLabel->SetValue("Filename");
    fileLabel->ResizeTo(Size{60, 20});
    fileLabel->MoveTo(Point{5, 285});
    add(fileLabel);

    fileEdit = NewEditBox();
    fileEdit->SetDefaults();
    fileEdit->SetValue("");
    fileEdit->SetName(PString("FileEdit"));
    fileEdit->ResizeTo(Size{200, 20});
    fileEdit->MoveTo(Point{70, 285});
    add(fileEdit);

    auto* maskLabel = NewStatic();
    maskLabel->SetDefaults();
    maskLabel->ResizeTo(Size{60, 20});
    maskLabel->MoveTo(Point{5, 310});
    maskLabel->SetValue("File mask");
    add(maskLabel);

    maskEdit = NewEditBox();
    maskEdit->SetDefaults();
    maskEdit->SetName(PString("Wildcards"));
    maskEdit->ResizeTo(Size{200, 20});
    maskEdit->MoveTo(Point{70, 310});
    add(maskEdit);

    auto* open = NewButton();
    open->SetDefaults();
    open->ResizeTo(Size{48, 20});
    open->MoveTo(Point{285, 285});
    open->SetValue("Open");
    open->SetName(PString("OpenButton"));
    add(open);

    auto* cancel = NewButton();
    cancel->SetDefaults();
    cancel->ResizeTo(Size{48, 20});
    cancel->MoveTo(Point{285, 310});
    cancel->SetName(PString("CancelButton"));
    cancel->SetValue("Cancel");
    add(cancel);
    BindKey(escapeDown, GetCallback(kDoClose));
}

bool __cdecl DialogOpenFile::Init()
{
    if (!FindChild(PString("Window"), true)) return false;
    list = static_cast<Scroller*>(FindChild(PString("List"), true));
    if (!list) return false;
    fileEdit = static_cast<EditBox*>(FindChild(PString("FileEdit"), true));
    if (!fileEdit) return false;
    maskEdit = static_cast<EditBox*>(FindChild(PString("Wildcards"), true));
    if (!maskEdit) return false;
    pathEdit = static_cast<Static*>(FindChild(PString("PathEdit"), true));
    if (!pathEdit) return false;
    auto* open = FindChild(PString("OpenButton"), true);
    if (!open) return false;
    auto* up = FindChild(PString("UpDirButton"), true);
    if (!up) return false;
    auto* root = FindChild(PString("RootDirButton"), true);
    if (!root) return false;
    auto* cancel = FindChild(PString("CancelButton"), true);
    if (!cancel) return false;

    SetCallback(kOnOpen, GetCallback(kDoClose));
    open->SetCallback(kOnClick, CallBack(this, &DialogOpenFile::DoOpenFile));
    cancel->SetCallback(kOnClick, GetCallback(kDoClose));
    maskEdit->SetCallback(kOnUpdate, CallBack(this, &DialogOpenFile::DoSetFileMask));
    up->SetCallback(kOnClick, CallBack(this, &DialogOpenFile::DoUpDir));
    root->SetCallback(kOnClick, CallBack(this, &DialogOpenFile::DoRootDir));
    list->SetArrangement(Group::Vertical);
    BindKey(escapeDown, GetCallback(kDoClose));
    fileMasks = PString("*.*");
    cwd = "/";
    drive = PString("");
    GetDesktop()->SetKeyFocus(fileEdit);
    SetEvents(true);
    return true;
}

void __cdecl DialogOpenFile::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kOnOpen) onOpen = callback;
    else if (key == kOnOk) onOk = callback;
    else Dialog::SetCallback(key, callback);
}

void __cdecl DialogOpenFile::SetCwd(const PString& path)
{
    if (const char* colon = std::strchr(path.Text(), ':')) {
        String prefix;
        prefix.Setn(path.Text(), static_cast<unsigned>(colon - path.Text()));
        drive = PString(prefix);
        cwd = colon + 1;
    } else {
        cwd = path.Text();
    }
    pathEdit->SetValue(cwd.text);
}

const char* __cdecl DialogOpenFile::GetCwd() { return cwd.text; }
void __cdecl DialogOpenFile::SetFileName(const PString& value) { fileEdit->SetValueString(value); }

void __cdecl DialogOpenFile::SetFileMasks(const PString& masks)
{
    fileMasks = masks;
    maskEdit->SetValueString(masks);
}

void __cdecl DialogOpenFile::EmptyFileView()
{
    list->DeleteAll();
    directories.Clear();
    files.Clear();
}

void __cdecl DialogOpenFile::SortFileLists()
{
    for (auto* item = directories.First(); item; item = directories.Next(item))
        AddFileToView(item->name, item->ext, 1);
    for (auto* item = files.First(); item; item = files.Next(item))
        AddFileToView(item->name, item->ext, 2);
}

void __cdecl DialogOpenFile::AddFileToView(const PString& name, const PString& ext, int type)
{
    if (type != 1 && type != 2) return;
    auto* control = GetDesktop()->GetFileType(name.Text(), ext.Text(), type);
    control->SetCallback(kOnSelect, CallBack(this, type == 1 ? &DialogOpenFile::DoDirSelect
                                                           : &DialogOpenFile::DoFileSelect));
    list->AddControl(control);
}

// The base hook is a bare return at 0x10008c00, called before publishing either list.
void __cdecl DialogOpenFile::I_DoOtherFileSetup() {}

void __cdecl DialogOpenFile::SetupFileList()
{
    File::Find find;
    String search;
    EmptyFileView();
    search = cwd.text;
    search += "*.*";
    if (find.Open(search, PString("IK"))) {
        do {
            File::Path path(find.name);
            char driveName[260], dir[260], stem[260], ext[260];
            ext[1] = 0;
            path.SplitPath(driveName, dir, stem, ext);
            path.DelPath();
            const bool isDirectory = find.IsDir();
            if (!isDirectory && !path.IsMatch(fileMasks.Text(), nullptr)) continue;
            auto& entries = isDirectory ? directories : files;
            auto* item = new Item(stem, ext + 1);
            auto* before = entries.First();
            while (before && _stricmp(before->name.Text(), item->name.Text()) < 0)
                before = entries.Next(before);
            if (before) {
                item->next = before;
                item->prev = before->prev;
                if (before->prev) before->prev->next = item;
                else entries.first = item;
                before->prev = item;
                ++entries.count;
            } else {
                entries.Add(item);
            }
        } while (find.Next());
    }
    find.Close();
    I_DoOtherFileSetup();
    SortFileLists();
}

void __cdecl DialogOpenFile::DoOpenFile()
{
    PString selected = fileEdit->GetValue();
    if (!selected.Text() || !*selected.Text()) return;
    if (useFullPath) {
        File::Path path;
        path.Make(drive.Text(), cwd.text);
        String full(path.text);
        full += selected;
        PString result(full);
        onOpen(PString(""), &result);
    } else {
        onOpen(PString(""), &selected);
    }
}

void __cdecl DialogOpenFile::DoRootDir()
{
    cwd.RootDir();
    SetupFileList();
}

void __cdecl DialogOpenFile::DoUpDir()
{
    cwd.PrevDir();
    pathEdit->SetValue(cwd.text);
    SetupFileList();
}

void __cdecl DialogOpenFile::DoSetFileMask()
{
    fileMasks = maskEdit->GetValue();
    SetupFileList();
}

void __cdecl DialogOpenFile::DoDirSelect()
{
    String selected(list->GetValue());
    selected += "/";
    File::Path path;
    path.Make(cwd.text, selected);
    SetCwd(PString(path.text));
    SetupFileList();
}

void __cdecl DialogOpenFile::DoFileSelect() { fileEdit->SetValueString(list->GetValue()); }

}  // namespace Jet::UI
