#pragma once

namespace Trainz {

struct Command {
    unsigned id;
    const char* name;
};

// Diagnostic roles inferred from build 61388, not original symbols or handler support.
// Where intent is unclear, describe only the observed operation or payload shape.
inline constexpr Command commands[] = {
    {0, "Session.NoOp"},
    {2, "Index.FilterAssets"},                         // Filter tree -> counted KUIDs
    {3, "Repair.Start"},                               // Log ID, flag
    {4, "Repair.Progress"},                            // Active, float, text
    {5, "Index.GetState"},
    {6, "Keywords.BackUp"},
    {7, "Keywords.Restore"},
    {8, "Index.SetState"},

    {20, "Asset.ReadConfig"},
    {21, "Asset.ReadInfo"},                            // KUID, options -> info record
    {22, "Asset.ResolveRecordKuid"},                   // Exact lookup, then map the record's linked KUID
    {23, "Asset.ReadPathPair"},                        // KUID, flag -> PString, String
    {24, "Asset.ReadNamedData"},
    {25, "Asset.WriteNamedData"},
    {26, "Kuid.ResolveSecondaryMap"},
    {27, "Kuid.ResolvePrimaryMap"},
    {28, "Asset.ReadStatusText"},
    {29, "Asset.ReadThumbnailInfo"},
    {30, "Edit.Open"},                                 // Returns a 64-bit handle and path strings
    {31, "Edit.ReleaseHandle"},
    {32, "Edit.ReadHandlePaths"},
    {33, "Edit.Revert"},
    {34, "Edit.Commit"},
    {35, "Edit.Create"},
    {36, "Asset.Delete"},
    {37, "Validation.CheckKuid"},
    {38, "Validation.CheckPath"},
    {39, "Install.FromDirectory"},
    {40, "Install.FromCdp"},
    {41, "Asset.SetSizeIfMissing"},
    {42, "Dependencies.ListForward"},
    {43, "Kuid.ListPrimaryAliases"},
    {44, "Dependencies.ListReverse"},
    {45, "Kuid.ListResolvedAliases"},
    {46, "Dependencies.HasForwardEdges"},
    {47, "Kuid.UpdateMapping"},                         // Two KUIDs
    {48, "Asset.ReadForPackaging"},
    {49, "Edit.Clone"},
    {50, "Asset.ToggleRating"},                        // Flag selects 5 or -1 in the byte also set by 55
    {51, "Asset.SetFlagBit0"},
    {52, "Asset.SetRecordText"},                       // KUID, String; record field 0x48
    {53, "Asset.SetSearchText"},                       // Field 0x54; rebuilds searchable text
    {54, "Asset.SetKeywords"},
    {55, "Asset.SetRatingByte"},
    {57, "Upload.DispatchTask"},
    {58, "Kuid.Generate"},
    {59, "Kuid.GetGeneratorAuthor"},
    {60, "Dependencies.HasReverseEdges"},
    {61, "Package.Build"},
    {62, "Asset.MarkFlagBit3"},
    {63, "Package.CompileScripts"},
    {64, "Asset.Compile"},
    {65, "Package.Install"},
    {66, "Kuid.ExpandAliasSet"},
    {70, "Asset.ReadInfoBatch"},
    {71, "Kuid.ResolveSecondaryBatch"},
    {72, "Index.CountRecords"},
    {73, "Index.RefreshLanguage"},
    {74, "Asset.UpdateMappingsAndSizes"},
    {75, "Kuid.ResolvePrimaryBatch"},
    {76, "Kuid.ResolveBatchWithRecordCheck"},

    {90, "Author.LookupById"},
    {91, "Author.LookupByName"},
    {94, "Author.QueryStatus"},                        // Word, flag -> bool
    {95, "Kuid.UpdateGeneratorAuthor"},
    {100, "Settings.ReadSection"},
    {101, "Settings.WriteSection"},
    {102, "Settings.ReadString"},                       // Two PStrings -> PString
    {103, "Settings.WriteString"},
    {104, "Settings.ReadWord"},                         // Two PStrings, default -> word
    {105, "Settings.WriteWord"},
    {106, "Settings.ReadKuid"},
    {107, "Settings.WriteKuid"},
    {120, "KuidData.Contains"},
    {121, "KuidData.ReadNamedEntry"},
    {122, "KuidData.WriteNamedEntry"},
    {123, "KuidData.Remove"},
    {130, "Index.Reset64BitMarker"},
    {131, "Index.ReadStringByOrdinal"},
    {132, "Index.CheckStringAndFlag"},                  // PString, flag -> bool
    {133, "Index.UpdateStringEntry"},                   // PString, flag; no result body
    {134, "Index.CountStringEntries"},
    {135, "Service.QueryStringPair"},                   // Two strings, flag -> word
    {136, "Service.SetModeWord"},
    {140, "CommandHost.RegisterConnection"},
    {141, "CommandHost.DeliverReply"},
    {150, "Prompt.DeliverReply"},
    {160, "Ticket.ReadStatusWord"},
    {161, "Ticket.ReadStatusFloat"},
    {182, "Index.ReadIdentifierText"},
    {183, "Index.ReadIdentifierFlag"},

    {190, "Archive.ListHandles"},
    {191, "Archive.FindByPath"},
    {192, "Archive.Create"},
    {193, "Archive.OpenFile"},
    {194, "Archive.FindByAssets"},
    {195, "Archive.RunHostSelection"},                  // Handle, KUIDs -> host operation -> KUIDs
    {196, "Archive.Remove"},
    {197, "Archive.SetLabel"},
    {198, "Archive.GetLabel"},
    {199, "Archive.SetLocation"},
    {200, "Archive.GetLocation"},
    {201, "Archive.ContainsAsset"},
    {202, "Archive.AddAsset"},
    {203, "Archive.RemoveAsset"},
    {204, "Archive.ListAssets"},
    {205, "Archive.CountAssets"},
    {206, "Archive.EstimateAssetBytes"},
    {207, "Archive.EstimateTotalBytes"},
    {208, "Archive.BeginEdit"},
    {209, "Archive.EndEdit"},
    {210, "Archive.CheckFile"},
    {211, "Archive.RunHostAtPath"},                     // Sets location, sends archive members, returns flag
    {220, "CommandHost.SetLaunchFlag"},
    {230, "Service.StartRequest"},
    {231, "Service.UpdateRequest"},                     // 64-bit handle, flag
    {232, "Service.ReadRequestResult"},
    {235, "DownloadStation.RequestRefresh"},
    {236, "DownloadStation.IsIdle"},
    {240, "Service.ReadStateFields"},
    {241, "Service.TriggerStateUpdate"},
    {243, "Kuid.ReadBaseAuthor"},
    {244, "Kuid.SetBaseAuthor"},
    {245, "Service.SetStateString"},
    {250, "Product.SetBuild"},
    {251, "Product.RemoveBuild"},
    {252, "Product.ReadBuild"},
    {253, "Product.ReadBuildText"},
    {254, "Product.ApplyDataTree"},
    {255, "Patch.CheckBuildRange"},
    {256, "Patch.MarkPrompted"},
    {257, "Patch.CheckPrompted"},
    {270, "Session.RequestShutdown"},
    {271, "Session.ReadStatusFlag"},
    {280, "Tni.OpenModule"},
    {281, "Tni.ReleaseHandle"},
    {282, "Tni.RejectSlot282"},                         // Both take the TNI lock and return failure
    {283, "Tni.RejectSlot283"},
    {290, "Service.CheckStructuredRequest"},
    {303, "ContentService.TriggerUpdate"},
    {304, "ContentService.SubmitStringTriple"},         // Three strings -> word
    {305, "ContentService.QueryWithFlag"},              // Flag -> bool
    {306, "ContentService.CheckStringWithLookup"},
    {307, "ContentService.CheckString"},
    {308, "ContentService.ReadStringSet"},
    {309, "ContentService.ReadCollection"},
    {310, "ContentService.ReadString"},
    {311, "ContentService.SubmitString"},
};

// Stock enqueue arguments, not an ordering guarantee. Direct dispatch bypasses them.
constexpr unsigned QueueClass(unsigned id)
{
    return id == 0 || id == 140 || id == 141 ? 12 : 28;
}

constexpr const Command* FindCommand(unsigned id)
{
    unsigned first = 0;
    unsigned end = sizeof(commands) / sizeof(commands[0]);
    while (first < end) {
        const unsigned mid = first + (end - first) / 2;
        if (commands[mid].id == id)
            return &commands[mid];
        if (commands[mid].id < id)
            first = mid + 1;
        else
            end = mid;
    }
    return nullptr;
}

static_assert(sizeof(commands) / sizeof(commands[0]) == 148);
static_assert([] {
    const Command* previous = nullptr;
    for (const Command& command : commands) {
        if (!command.name || !*command.name || (previous && previous->id >= command.id))
            return false;
        previous = &command;
    }
    return true;
}());
static_assert(FindCommand(0) == commands && !FindCommand(1) && FindCommand(311) == commands + 147);

} // namespace Trainz
