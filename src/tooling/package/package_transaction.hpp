#pragma once
#include "tooling/package/package_metadata.hpp"
namespace jls::packages {
void recoverInterrupted(const std::filesystem::path& root);
void applyPlan(const std::filesystem::path& root,std::vector<Package>& plan,
    const std::string& manifest,const std::string& snapshotManifest,const std::string& snapshotLock,bool force);
}
