// SPDX-License-Identifier: GPL-3.0-or-later
#include "stores/profile_store.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
namespace fs=std::filesystem; using namespace playden::profiles;
static std::string Read(fs::path p){std::ifstream f(p);return std::string(std::istreambuf_iterator<char>(f),{});}
static void Write(fs::path p,std::string v){fs::create_directories(p.parent_path());std::ofstream f(p);f<<v;}
int main(){auto root=fs::temp_directory_path()/"playden-profile-test";fs::remove_all(root);fs::create_directories(root);
 Write(root/"session.v1","steam-A");Write(root/"epic/session","epic-A");Write(root/"gog/session","gog-A");
 ProfileStore ps(root.string());std::string err;
 assert(ps.EnsureMigrated(Store::kSteam,"Main",&err));assert(ps.EnsureMigrated(Store::kEpic,"EpicMain",&err));assert(ps.EnsureMigrated(Store::kGog,"GogMain",&err));
 assert(Read(root/"session.v1")=="steam-A");assert(Read(root/"profiles/steam/profile-1/session.v1")=="steam-A");
 struct stat st{};assert(stat((root/"profiles/steam/profile-1/session.v1").c_str(),&st)==0&&(st.st_mode&0777)==0600);
 // 20 slots, unlimited
 std::string last;for(int i=0;i<20;i++)last=ps.AddEmpty(Store::kSteam,&err);assert(ps.List(Store::kSteam).size()>=21);
 // switch to empty, login B, snapshot, switch back (rotation saved)
 assert(ps.SwitchTo(Store::kSteam,last,&err));assert(!fs::exists(root/"session.v1"));
 Write(root/"session.v1","steam-B");assert(ps.SnapshotActive(Store::kSteam,last,"Second",&err));
 assert(ps.SwitchTo(Store::kSteam,"profile-1",&err));assert(Read(root/"session.v1")=="steam-A");
 assert(ps.SwitchTo(Store::kSteam,last,&err));assert(Read(root/"session.v1")=="steam-B");
 // per-store independence
 assert(Read(root/"epic/session")=="epic-A");assert(ps.ActiveId(Store::kEpic)=="profile-1");
 // corrupt/empty target treated as empty login slot, previous preserved in its slot
 auto empty=ps.AddEmpty(Store::kEpic,&err);Write(root/"profiles/epic"/empty/"session","");
 assert(ps.SwitchTo(Store::kEpic,empty,&err));assert(Read(root/"profiles/epic/profile-1/session")=="epic-A");
 assert(ps.SwitchTo(Store::kEpic,"profile-1",&err));assert(Read(root/"epic/session")=="epic-A");
 // remove non-active only
 assert(!ps.Remove(Store::kSteam,last,&err));assert(ps.SwitchTo(Store::kSteam,"profile-1",&err));assert(ps.Remove(Store::kSteam,last,&err));
 std::printf("profile_store ok\n");return 0;}
