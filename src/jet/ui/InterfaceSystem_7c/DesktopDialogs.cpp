#include "Desktop.h"
#include "DialogUtils.h"

namespace Jet::UI {
namespace {

void AppendExtension(PString& name, const char* extension)
{
    name.node = PString::Cache()->Ins(name.node, reinterpret_cast<const unsigned char*>(extension), name.Length());
}

Dialog* CreateDialogInstance(DialogInstance& instance, bool edit, unsigned long* crc = nullptr)
{
    Dialog* result = nullptr;
    if (!instance.Lock().code) {
        result = instance.Create(edit);
        if (crc) *crc = instance.GetCRC();
    }
    instance.Unlock();
    return result;
}

void SetLoadFlags(Dialog* dialog, bool edit)
{
    dialog->SetEditable(edit);
    dialog->SetDroppable(edit);
}

// Unlike the legacy char* load, the job and resource paths attach after graphics setup
// and retain the result even if InitAll marks it for termination.
void AttachDialog(Desktop& desktop, Dialog* dialog, const PString& file, bool edit)
{
    dialog->InitGraphics();
    dialog->InitMissingGraphics();
    dialog->SetFile(file);
    desktop.AddDialog(dialog);
    desktop.GetState()->RegisterCallbackSystem(nullptr);
    if (dialog->InitAll()) {
        if (dialog->IsEvents()) desktop.SetKeyFocus(dialog);
        desktop.RefreshMouse();
    } else if (!edit) {
        dialog->Terminate();
    }
    desktop.GetState()->RegisterCallbackSystem(nullptr);
}

}  // namespace

void __cdecl Desktop::AddDialog(Dialog* item)
{
    auto& tree = context->regions;
    const int depth = item->GetDepth();
    for (Region* region = tree.First(); region; region = region->Next()) {
        auto* other = dynamic_cast<Dialog*>(region);
        if (other && other->GetDepth() > depth) {
            tree.InsertBefore(item, region);
            return;
        }
    }
    tree.Add(item);
}

Dialog* __cdecl Desktop::LoadDialog(const char* file, bool edit, bool background)
{
    DialogInstance instance;
    instance.Init(database, PString(file));
    Dialog* result = CreateDialogInstance(instance, edit);
    if (!result) return nullptr;

    result->SetDepth(edit ? 2000 : background ? 1000 : 3000);
    AddDialog(result);
    SetLoadFlags(result, edit);
    result->SetDirty(true);
    result->InitGraphics();
    result->InitMissingGraphics();
    if (result->InitAll()) {
        if (result->IsEvents()) SetKeyFocus(result);
    } else if (!edit) {
        result->Terminate();
        return nullptr;
    }
    return result;
}

bool __cdecl Desktop::SaveDialog(Dialog* item)
{
    if (!item) return false;
    auto* root = new ConfigData(PString(""));
    ConfigParser parser(root);
    auto* node = new ConfigData(PString("Node"));
    *root << node;
    item->GetProperties(*node, true);

    const ResourceDatabase* db = item->GetResourceDatabase();
    if (!db) db = database;
    PString path = db->GetFileName(item->GetFile());
    AppendExtension(path, ".txt");
    return parser.Save(path.Text(), false, 0);
}

DialogMessage* __cdecl Desktop::DisplayMessage(const PString& message)
{
    static bool displaying = false;
    if (displaying) return nullptr;
    displaying = true;
    auto* result = static_cast<DialogMessage*>(LoadDialog("Message.dialog", false, false));
    if (result) {
        result->SetCaption(PString("Note!"));
        result->SetMessage(message, 0);
        result->SetOk();
    }
    displaying = false;
    return result;
}

void __cdecl Desktop::LoadDialogJob(const PString& file, const CallBack& done, bool edit, bool background)
{
    DialogInstance instance;
    instance.Init(database, file);
    Dialog* result = CreateDialogInstance(instance, edit);
    if (!result) return;

    result->SetDepth(edit ? 2000 : background ? 1000 : 3000);
    SetLoadFlags(result, edit);
    AttachDialog(*this, result, file, edit);
    done(PString("Dialog"), result);
}

Dialog* __cdecl Desktop::LoadDialog(const PString& name, const ResourceDatabase* db, LoadOptions options)
{
    PString file(name);
    if (!file.node || PString::Cache()->Find(file.node, '.', 0) == -1) AppendExtension(file, ".dialog");

    DialogInstance instance;
    instance.Init(db, file);
    const bool edit = (options & LoadForEdit) != 0;
    unsigned long crc = 0;
    Dialog* result = CreateDialogInstance(instance, edit, &crc);
    if (!result) return nullptr;

    try {
        if (edit) result->SetDepth(2000);
        SetLoadFlags(result, edit);
        result->SetLoadCRC(crc);
        AttachDialog(*this, result, file, edit);
    } catch (...) {
        // The resource loader's handler at 0x12036 unlinks before releasing the entire subtree.
        result->Unlink();
        ReleaseTree(result);
        return nullptr;
    }
    return result;
}

void __cdecl Desktop::LoadDialog(const PString& name, const ResourceDatabase* db, const CallBack& done,
                                 LoadOptions options)
{
    Dialog* result = LoadDialog(name, db, options);
    done(PString("Dialog"), result);
}

}  // namespace Jet::UI
