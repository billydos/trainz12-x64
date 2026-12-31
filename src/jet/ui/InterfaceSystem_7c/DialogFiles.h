#pragma once

#include "Dialog.h"
#include "State.h"

namespace Jet::UI {

class EditBox;
class Scroller;
class Static;

class DialogFiles : public Dialog {
public:
    DialogFiles();
    __declspec(dllexport) ~DialogFiles() override;
    bool __cdecl Init() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    const PString& __cdecl GetFullFileName() const;
    const PString& __cdecl GetFileName() const;
    const PString& __cdecl GetDirectory() const;
    void __cdecl RefreshFiles();
    void __cdecl SetDirectory(const PString&);
    void __cdecl SetWildcards(const PString&);
    void __cdecl SetFileName(const PString&);

private:
    void __cdecl OnWildcardsUpdate();
    void __cdecl OnDirectoryUpdate();
    void __cdecl OnDefPathClick();
    void __cdecl OnUpPathClick();
    void __cdecl OnOpenClick();
    void __cdecl OnCancelClick();
    void __cdecl OnListSelect();
    void __cdecl OnListDoubleClickSelect();

    PString fullFileName, fileName;                 // +0xe0
    PString databaseName, directory;                // +0xe8
    PString defaultDirectory, editedDirectory;      // +0xf0
    PString wildcards, editedWildcards;             // +0xf8
    CallBack onOpen, onSelect;                      // +0x100
};
JET_LAYOUT32(sizeof(DialogFiles) == 0x114);

class DialogOpenFile : public Dialog {
public:
    DialogOpenFile();
    __declspec(dllexport) ~DialogOpenFile() override;
    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    virtual void __cdecl AddFileToView(const PString&, const PString&, int);
    virtual void __cdecl I_DoOtherFileSetup();
    virtual void __cdecl SetupFileList();
    virtual void __cdecl DoFileSelect();
    virtual void __cdecl DoOpenFile();

    void __cdecl SetUseFullPath(bool);
    bool __cdecl IsUseFullPath() const;
    const char* __cdecl GetCwd();
    void __cdecl SetCwd(const PString&);
    void __cdecl SetFileName(const PString&);
    void __cdecl SetFileMasks(const PString&);
    void __cdecl SortFileLists();
    void __cdecl DoRootDir();
    void __cdecl DoUpDir();
    void __cdecl DoSetFileMask();
    void __cdecl DoDirSelect();

private:
    void __cdecl EmptyFileView();
    struct Item : DLListNode {
        JET_HEAP_OBJECT
        Item(const char* name, const char* ext) : name(name), ext(ext) {}
        PString name, ext;
    };
    DLList<Item> directories, files;                // +0xe0
    CallBack onOk, onOpen;                         // +0xf8
    PString fileMasks;                             // +0x100
    File::Path cwd;                                // +0x104
    PString drive;                                 // +0x208
    Scroller* list = nullptr;
    EditBox* fileEdit = nullptr;
    EditBox* maskEdit = nullptr;
    Static* pathEdit = nullptr;
    unsigned useFullPath : 1 = true;               // +0x21c
    unsigned reserved220[2];
};
JET_LAYOUT32(sizeof(DialogOpenFile) == 0x234);

}  // namespace Jet::UI
