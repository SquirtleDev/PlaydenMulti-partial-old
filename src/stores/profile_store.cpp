// SPDX-License-Identifier: GPL-3.0-or-later
#include "stores/profile_store.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
namespace playden::profiles {
const char* StoreName(Store s){return s==Store::kSteam?"steam":s==Store::kEpic?"epic":"gog";}
static std::string ActiveRel(Store s){return s==Store::kSteam?"session.v1":s==Store::kEpic?"epic/session":"gog/session";}
static std::string SlotRel(Store s,const std::string&id){return std::string("profiles/")+StoreName(s)+"/"+id+(s==Store::kSteam?"/session.v1":"/session");}
static bool ValidId(const std::string&id){if(id.empty()||id.size()>64)return false;for(char c:id)if(!(c>='a'&&c<='z'||c>='0'&&c<='9'||c=='-'||c=='_'))return false;return true;}
static std::string Clean(std::string v){for(char&c:v)if(c=='\t'||c=='\n'||c=='\r')c=' ';if(v.size()>80)v.resize(80);return v.empty()?"Account":v;}
static bool Mkdirs(const std::string&p){std::string cur;for(size_t i=0;i<=p.size();i++){if(i==p.size()||p[i]=='/'){if(!cur.empty()&&cur!="/"){struct stat st{};if(lstat(cur.c_str(),&st)!=0){if(mkdir(cur.c_str(),0777)!=0)return false;}else if(!S_ISDIR(st.st_mode))return false;} }if(i<p.size())cur+=p[i];}return true;}
static bool ReadFile(const std::string&p,std::string*out){struct stat st{};if(lstat(p.c_str(),&st)!=0||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>1048576)return false;int fd=open(p.c_str(),O_RDONLY|O_NOFOLLOW);if(fd<0)return false;out->resize(st.st_size);size_t n=0;while(n<out->size()){ssize_t r=read(fd,&(*out)[n],out->size()-n);if(r<=0){close(fd);return false;}n+=r;}close(fd);return true;}
static bool WriteAtomic(const std::string&p,const std::string&data){size_t slash=p.rfind('/');if(slash!=std::string::npos&&!Mkdirs(p.substr(0,slash)))return false;std::string tmp=p+".tmp-profile";int fd=open(tmp.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);if(fd<0)return false;fchmod(fd,0600);size_t n=0;while(n<data.size()){ssize_t w=write(fd,data.data()+n,data.size()-n);if(w<=0){close(fd);unlink(tmp.c_str());return false;}n+=w;}if(fsync(fd)!=0){close(fd);unlink(tmp.c_str());return false;}close(fd);if(rename(tmp.c_str(),p.c_str())!=0){unlink(tmp.c_str());return false;}return true;}
struct Entry{Store store;std::string id,name;};
static bool ParseStore(const std::string&v,Store*s){if(v=="steam")*s=Store::kSteam;else if(v=="epic")*s=Store::kEpic;else if(v=="gog")*s=Store::kGog;else return false;return true;}
// index.v1 lines: slot<TAB>store<TAB>id<TAB>name ; active<TAB>store<TAB>id
static void LoadIndex(const std::string&root,std::vector<Entry>*e,std::string active[3]){std::string data;if(!ReadFile(root+"/profiles/index.v1",&data))return;size_t pos=0;while(pos<data.size()){size_t nl=data.find('\n',pos);std::string line=data.substr(pos,nl==std::string::npos?std::string::npos:nl-pos);pos=nl==std::string::npos?data.size():nl+1;std::vector<std::string>f;size_t p=0;while(true){size_t t=line.find('\t',p);f.push_back(line.substr(p,t==std::string::npos?std::string::npos:t-p));if(t==std::string::npos)break;p=t+1;}Store s;if(f.size()>=4&&f[0]=="slot"&&ParseStore(f[1],&s)&&ValidId(f[2]))e->push_back({s,f[2],Clean(f[3])});else if(f.size()>=3&&f[0]=="active"&&ParseStore(f[1],&s)&&ValidId(f[2]))active[(int)s]=f[2];}}
static bool SaveIndex(const std::string&root,const std::vector<Entry>&e,const std::string active[3]){std::string out;for(auto&x:e)out+="slot\t"+std::string(StoreName(x.store))+"\t"+x.id+"\t"+Clean(x.name)+"\n";for(int i=0;i<3;i++)if(!active[i].empty())out+="active\t"+std::string(StoreName((Store)i))+"\t"+active[i]+"\n";if(out.empty())out="empty\n";return WriteAtomic(root+"/profiles/index.v1",out);}
static bool Fail(std::string*e,const char*m){if(e)*e=m;return false;}
bool ProfileStore::EnsureMigrated(Store store,const std::string&name,std::string*error){std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);for(auto&x:e)if(x.store==store)return true;std::string data;if(!ReadFile(root_+"/"+ActiveRel(store),&data))return true; // signed out: nothing to preserve
 if(!WriteAtomic(root_+"/"+SlotRel(store,"profile-1"),data))return Fail(error,"could not copy existing sign-in to Profile 1");e.push_back({store,"profile-1",Clean(name)});a[(int)store]="profile-1";if(!SaveIndex(root_,e,a))return Fail(error,"could not save profile index");return true;}
std::vector<Slot> ProfileStore::List(Store store) const {std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);std::vector<Slot>out;for(auto&x:e)if(x.store==store){std::string d;out.push_back({x.id,x.name,a[(int)store]==x.id,ReadFile(root_+"/"+SlotRel(store,x.id),&d)});}return out;}
std::string ProfileStore::ActiveId(Store store) const {std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);return a[(int)store];}
std::string ProfileStore::AddEmpty(Store store,std::string*error){std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);int n=1;while(true){std::string id="profile-"+std::to_string(n);bool used=false;for(auto&x:e)if(x.store==store&&x.id==id)used=true;if(!used){e.push_back({store,id,"Account "+std::to_string(n)});if(!SaveIndex(root_,e,a)){Fail(error,"could not save profile index");return "";}return id;}n++;}}
bool ProfileStore::SnapshotActive(Store store,const std::string&id,const std::string&name,std::string*error){if(!ValidId(id))return Fail(error,"invalid profile");std::string data;if(!ReadFile(root_+"/"+ActiveRel(store),&data))return Fail(error,"no active sign-in to save");if(!WriteAtomic(root_+"/"+SlotRel(store,id),data))return Fail(error,"could not save profile");std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);bool found=false;for(auto&x:e)if(x.store==store&&x.id==id){x.name=Clean(name);found=true;}if(!found)e.push_back({store,id,Clean(name)});a[(int)store]=id;return SaveIndex(root_,e,a)||Fail(error,"could not save profile index");}
bool ProfileStore::SwitchTo(Store store,const std::string&id,std::string*error){if(!ValidId(id))return Fail(error,"invalid profile");std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);bool exists=false;for(auto&x:e)if(x.store==store&&x.id==id)exists=true;if(!exists)return Fail(error,"profile not found");std::string cur=a[(int)store];std::string active_data;bool have_active=ReadFile(root_+"/"+ActiveRel(store),&active_data);
 // Save current (captures rotated tokens), never delete it.
 if(have_active&&!cur.empty()&&cur!=id&&!WriteAtomic(root_+"/"+SlotRel(store,cur),active_data))return Fail(error,"could not save current account; nothing changed");
 std::string target;bool have_target=ReadFile(root_+"/"+SlotRel(store,id),&target);
 if(have_target){if(!WriteAtomic(root_+"/"+ActiveRel(store),target)){if(have_active)WriteAtomic(root_+"/"+ActiveRel(store),active_data);return Fail(error,"switch failed; previous account restored");}}
 else { // empty slot = add-account login flow; previous slot file already saved above
   unlink((root_+"/"+ActiveRel(store)).c_str()); }
 a[(int)store]=id;if(!SaveIndex(root_,e,a)){if(have_active)WriteAtomic(root_+"/"+ActiveRel(store),active_data);return Fail(error,"could not save profile index; previous account restored");}return true;}
bool ProfileStore::Remove(Store store,const std::string&id,std::string*error){std::vector<Entry>e;std::string a[3];LoadIndex(root_,&e,a);if(a[(int)store]==id)return Fail(error,"switch away before removing the active account");e.erase(std::remove_if(e.begin(),e.end(),[&](Entry&x){return x.store==store&&x.id==id;}),e.end());unlink((root_+"/"+SlotRel(store,id)).c_str());return SaveIndex(root_,e,a)||Fail(error,"could not save profile index");}
}  // namespace playden::profiles
