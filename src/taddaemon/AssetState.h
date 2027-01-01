#pragma once

#include "KUID.h"
#include <optional>

namespace Trainz {

struct AssetIndex;
struct AssetRecord;
class TStream;

// Command names refer to the RPC maps: primary +4C, secondary +68.
KUID ResolvePrimary(const AssetIndex& index, KUID id);
KUID ResolveSecondary(const AssetIndex& index, KUID id);
KUID ResolveAvailable(const AssetIndex& index, KUID id);

bool IsInstalled(const AssetRecord& record);
bool IsModified(const AssetRecord& record);
bool IsListed(const AssetIndex& index, const AssetRecord& record);
bool IsLocal(const AssetIndex& index, const AssetRecord& record);
bool PrimaryMatchesSecondary(const AssetIndex& index, const AssetRecord& record);
bool IsObsolete(const AssetIndex& index, const AssetRecord& record);
bool IsArchived(const AssetIndex& index, const AssetRecord& record);
// Read persisted validation results only; never open or validate a package.
bool IsFaulty(const AssetIndex& index, const AssetRecord& record);
bool HasWarnings(const AssetIndex& index, const AssetRecord& record);
void InvalidateDependencies(AssetIndex& index);
// Clear only cached ancestors of a changed validation result. SQL failure leaves the graph untouched.
bool InvalidateDependents(AssetIndex& index, KUID changed, bool faultsOnly = false);
// An uncached lookup that cannot read the graph is not a negative result.
std::optional<bool> HasMissingDependencies(const AssetIndex& index, const AssetRecord& record);
std::optional<bool> HasFaultyDependencies(const AssetIndex& index, const AssetRecord& record);

bool IsAssetQuery(unsigned command);
bool DispatchAssetQuery(unsigned command, const AssetIndex& index, TStream& input, TStream& output);

}  // namespace Trainz
