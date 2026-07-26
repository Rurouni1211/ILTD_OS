#include "shell/shell.h"
#include "gui/window.h"
#include "fs/vfs.h"
#include "fs/fat32.h"
#include "drivers/ata.h"
#include "task/scheduler.h"
#include "user/usermode.h"
#include "audio/speaker.h"
#include "pci/pci.h"
#include "net/network.h"
#include "arch/x86_64/pit.h"
#include "memory/heap.h"
#include "memory/pmm.h"
#include <stddef.h>
#include <stdint.h>

#define OUT_CAP 8192
#define LINE_CAP 256
#define HISTORY_MAX 16
#define HISTORY_LINE 128

static char output[OUT_CAP];
static size_t out_len;
static char line[LINE_CAP];
static size_t line_len;
static char cwd[VFS_PATH_MAX];
static char history[HISTORY_MAX][HISTORY_LINE];
static size_t history_count;

static size_t slen(const char *s){size_t n=0;while(s&&s[n])n++;return n;}
static int seq(const char*a,const char*b){while(*a&&*b){if(*a++!=*b++)return 0;}return *a==*b;}
static void scopy(char*d,const char*s,size_t c){size_t i=0;if(!c)return;while(s&&s[i]&&i+1<c){d[i]=s[i];i++;}d[i]=0;}
static void append_char(char c){if(out_len+1>=OUT_CAP){size_t drop=OUT_CAP/3;for(size_t i=drop;i<out_len;i++)output[i-drop]=output[i];out_len-=drop;}output[out_len++]=c;output[out_len]=0;}
static void print(const char*s){while(s&&*s)append_char(*s++);}
static void println(const char*s){print(s);append_char('\n');}
static uint32_t parse_u32(const char*s){uint32_t v=0;while(*s>='0'&&*s<='9'){v=v*10u+(uint32_t)(*s-'0');s++;}return v;}
static void print_u64(uint64_t v){char b[21];size_t n=0;if(!v){append_char('0');return;}while(v&&n<sizeof(b)){b[n++]=(char)('0'+v%10);v/=10;}while(n)append_char(b[--n]);}
static void print_u32(uint32_t v){print_u64(v);}
static void print_hex16(uint16_t v){const char*h="0123456789ABCDEF";print("0x");for(int i=3;i>=0;i--)append_char(h[(v>>(i*4))&15]);}
static const char*skip(const char*s){while(*s==' ')s++;return s;}
static int token(const char**p,char*out,size_t cap){const char*s=skip(*p);size_t n=0;if(!*s){out[0]=0;*p=s;return 0;}while(*s&&*s!=' '){if(n+1<cap)out[n++]=*s;s++;}out[n]=0;*p=s;return 1;}
static const char*base_name(const char*p){const char*b=p;for(size_t i=0;p&&p[i];i++)if(p[i]=='/'&&p[i+1])b=p+i+1;return b;}

static void normalize(const char *input,char*out,size_t cap){
    char temp[VFS_PATH_MAX];size_t n=0;
    if(input&&input[0]=='/')scopy(temp,input,sizeof(temp));
    else{scopy(temp,cwd,sizeof(temp));n=slen(temp);if(n>1&&temp[n-1]!='/'){temp[n++]='/';temp[n]=0;}for(size_t i=0;input&&input[i]&&n+1<sizeof(temp);i++)temp[n++]=input[i];temp[n]=0;}
    char parts[16][VFS_NAME_MAX+1];size_t count=0;const char*p=temp;
    while(*p){while(*p=='/')p++;if(!*p)break;char part[VFS_NAME_MAX+1];size_t k=0;while(*p&&*p!='/'){if(k<VFS_NAME_MAX)part[k++]=*p;p++;}part[k]=0;if(seq(part,"."))continue;if(seq(part,"..")){if(count)count--;continue;}if(count<16)scopy(parts[count++],part,sizeof(parts[0]));}
    n=0;if(cap){out[n++]='/';}for(size_t i=0;i<count&&n+1<cap;i++){if(n>1)out[n++]='/';for(size_t j=0;parts[i][j]&&n+1<cap;j++)out[n++]=parts[i][j];}out[n]=0;
}

static void history_add(const char*s){if(!s||!*s)return;if(history_count<HISTORY_MAX){scopy(history[history_count++],s,HISTORY_LINE);}else{for(size_t i=1;i<HISTORY_MAX;i++)scopy(history[i-1],history[i],HISTORY_LINE);scopy(history[HISTORY_MAX-1],s,HISTORY_LINE);}}
static void list_cb(const vfs_info_t*i,void*c){(void)c;print(i->type==VFS_NODE_DIRECTORY?"drwxr-xr-x  ":"-rw-r--r--  ");print_u64(i->size);print("  ");println(i->name);}
static void names_cb(const vfs_info_t*i,void*c){(void)c;print(i->name);print(i->type==VFS_NODE_DIRECTORY?"/  ":"  ");}
static void fat_cb(const char*n,uint32_t s,int d,void*c){(void)c;print(d?"[D] ":"[F] ");print(n);if(!d){print(" ");print_u32(s);}append_char('\n');}
static int read_file(const char*path,char*buf,size_t cap,size_t*n){return vfs_read(path,buf,cap,n);}
static int contains(const char*text,const char*pat){if(!*pat)return 1;for(size_t i=0;text[i];i++){size_t j=0;while(pat[j]&&text[i+j]==pat[j])j++;if(!pat[j])return 1;}return 0;}

static void print_help(void){
println("ILTD shell commands (Linux-like subset):");
println("help man clear reset history echo printf pwd cd ls dir tree find");
println("browser mediaplayer vlc imageviewer appcenter apps files");
println("mkdir rmdir touch cat head tail wc grep write rm cp mv rename stat");
println("basename dirname uname hostname whoami id date uptime free env printenv");
println("which type true false ps kill sleep diskinfo fatinfo fatls fatcat fatwrite");
println("beep tone mute pci lspci netinfo ifconfig ping reboot shutdown");
println("Note: this is ILTD OS, not GNU/Linux. Unsupported commands explain why.");
}

static void show_man(const char*cmd){if(!cmd[0]){println("What manual page do you want? Example: man ls");return;}print(cmd);print(" - ILTD OS built-in command\n");if(seq(cmd,"ls"))println("Usage: ls [-l] [PATH]  List RAM VFS entries.");else if(seq(cmd,"cp"))println("Usage: cp SOURCE DESTINATION_DIRECTORY");else if(seq(cmd,"mv"))println("Usage: mv SOURCE DESTINATION_DIRECTORY");else if(seq(cmd,"grep"))println("Usage: grep TEXT FILE");else if(seq(cmd,"find"))println("Usage: find [PATH]  Lists one directory level in this build.");else if(seq(cmd,"write"))println("Usage: write FILE TEXT  Replaces file contents.");else println("No detailed manual is installed. Run help for the command list.");}

static void unsupported(const char*cmd,const char*why){print(cmd);print(": not available: ");println(why);}

static void execute(void){
const char*p=line;char cmd[32],a[128],b[128],path[256],path2[256];token(&p,cmd,sizeof(cmd));if(!cmd[0])return;
if(seq(cmd,"help")){print_help();}
else if(seq(cmd,"browser")||seq(cmd,"mediaplayer")||seq(cmd,"vlc")||seq(cmd,"imageviewer")||seq(cmd,"appcenter")||seq(cmd,"apps")||seq(cmd,"files")){wm_open_application(cmd);print("Opened ");println(cmd);}
else if(seq(cmd,"man")){token(&p,a,sizeof(a));show_man(a);}
else if(seq(cmd,"clear")||seq(cmd,"reset")){out_len=0;output[0]=0;}
else if(seq(cmd,"history")){for(size_t i=0;i<history_count;i++){print_u64(i+1);print("  ");println(history[i]);}}
else if(seq(cmd,"echo")||seq(cmd,"printf")){print(skip(p));if(seq(cmd,"echo"))append_char('\n');}
else if(seq(cmd,"pwd")){println(cwd);}
else if(seq(cmd,"cd")){if(!token(&p,a,sizeof(a)))scopy(a,"/HOME",sizeof(a));normalize(a,path,sizeof(path));vfs_node_type_t t;if(vfs_type(path,&t)&&t==VFS_NODE_DIRECTORY)scopy(cwd,path,sizeof(cwd));else println("cd: no such directory");}
else if(seq(cmd,"ls")||seq(cmd,"dir")){int long_form=0;if(token(&p,a,sizeof(a))&&seq(a,"-l")){long_form=1;token(&p,a,sizeof(a));}if(!a[0])scopy(a,cwd,sizeof(a));normalize(a,path,sizeof(path));if(!vfs_list(path,long_form?list_cb:names_cb,NULL))println("ls: cannot access path");else if(!long_form)append_char('\n');}
else if(seq(cmd,"tree")||seq(cmd,"find")){if(!token(&p,a,sizeof(a)))scopy(a,cwd,sizeof(a));normalize(a,path,sizeof(path));println(path);if(!vfs_list(path,list_cb,NULL))println("find: path not found");}
else if(seq(cmd,"mkdir")||seq(cmd,"touch")){if(!token(&p,a,sizeof(a)))println("missing operand");else{normalize(a,path,sizeof(path));int ok=seq(cmd,"mkdir")?vfs_mkdir(path):vfs_create(path);println(ok?"ok":"operation failed");}}
else if(seq(cmd,"rmdir")||seq(cmd,"rm")){if(token(&p,a,sizeof(a))&&seq(a,"-r"))token(&p,a,sizeof(a));if(!a[0])println("missing operand");else{normalize(a,path,sizeof(path));println(vfs_delete(path)?"removed":"remove failed");}}
else if(seq(cmd,"cat")||seq(cmd,"head")||seq(cmd,"tail")||seq(cmd,"wc")){if(!token(&p,a,sizeof(a)))println("missing file");else{normalize(a,path,sizeof(path));char buf[2049];size_t n;if(!read_file(path,buf,2048,&n)){println("cannot read file");}else{buf[n]=0;if(seq(cmd,"wc")){size_t lines=0,words=0;int in=0;for(size_t i=0;i<n;i++){if(buf[i]=='\n')lines++;int space=buf[i]==' '||buf[i]=='\n'||buf[i]=='\t';if(!space&&!in){words++;in=1;}if(space)in=0;}print_u64(lines);append_char(' ');print_u64(words);append_char(' ');print_u64(n);append_char(' ');println(a);}else if(seq(cmd,"head")){size_t lines=0;for(size_t i=0;i<n&&lines<10;i++){append_char(buf[i]);if(buf[i]=='\n')lines++;}if(n&&buf[n-1]!='\n')append_char('\n');}else if(seq(cmd,"tail")){size_t start=n,lines=0;while(start>0&&lines<10){start--;if(buf[start]=='\n'&&start+1<n)lines++;}if(start<n&&buf[start]=='\n')start++;print(buf+start);append_char('\n');}else{print(buf);append_char('\n');}}}}
else if(seq(cmd,"grep")){if(!token(&p,a,sizeof(a))||!token(&p,b,sizeof(b)))println("usage: grep TEXT FILE");else{normalize(b,path,sizeof(path));char buf[2049];size_t n;if(read_file(path,buf,2048,&n)){buf[n]=0;const char*s=buf;char row[256];while(*s){size_t k=0;while(*s&&*s!='\n'&&k+1<sizeof(row))row[k++]=*s++;row[k]=0;if(*s=='\n')s++;if(contains(row,a))println(row);}}else println("grep: cannot read file");}}
else if(seq(cmd,"write")){if(!token(&p,a,sizeof(a)))println("usage: write FILE TEXT");else{normalize(a,path,sizeof(path));if(!vfs_exists(path))vfs_create(path);const char*text=skip(p);println(vfs_write(path,text,slen(text))?"written":"write failed");}}
else if(seq(cmd,"cp")||seq(cmd,"mv")){if(!token(&p,a,sizeof(a))||!token(&p,b,sizeof(b)))println("usage: cp/mv SOURCE DESTINATION_DIRECTORY");else{normalize(a,path,sizeof(path));normalize(b,path2,sizeof(path2));int ok=seq(cmd,"cp")?vfs_copy(path,path2):vfs_move(path,path2);println(ok?"ok":"operation failed");}}
else if(seq(cmd,"rename")){if(!token(&p,a,sizeof(a))||!token(&p,b,sizeof(b)))println("usage: rename PATH NEW_NAME");else{normalize(a,path,sizeof(path));println(vfs_rename(path,b)?"renamed":"rename failed");}}
else if(seq(cmd,"stat")){if(!token(&p,a,sizeof(a)))println("missing path");else{normalize(a,path,sizeof(path));vfs_node_type_t t;if(vfs_type(path,&t)){print("File: ");println(path);print("Type: ");println(t==VFS_NODE_DIRECTORY?"directory":"regular file");if(t==VFS_NODE_FILE){char buf[2049];size_t n;if(vfs_read(path,buf,2048,&n)){print("Size: ");print_u64(n);println(" bytes");}}}else println("stat: not found");}}
else if(seq(cmd,"basename")){if(token(&p,a,sizeof(a)))println(base_name(a));else println("basename: missing operand");}
else if(seq(cmd,"dirname")){if(!token(&p,a,sizeof(a)))println("dirname: missing operand");else{size_t n=slen(a);while(n>1&&a[n-1]=='/')n--;while(n>0&&a[n-1]!='/')n--;if(n==0)println(".");else{a[n>1?n-1:1]=0;println(a);}}}
else if(seq(cmd,"uname")){println("ILTD OS 0.22 x86_64");}
else if(seq(cmd,"hostname")){println("iltd-pc");}
else if(seq(cmd,"whoami")){println("iltd");}
else if(seq(cmd,"id")){println("uid=0(iltd) gid=0(system) groups=0(system)");}
else if(seq(cmd,"date")){print("PIT ticks since boot: ");print_u64(pit_ticks());println(" (RTC clock not implemented)");}
else if(seq(cmd,"uptime")){uint64_t sec=pit_ticks()/100;print("up ");print_u64(sec/3600);print("h ");print_u64((sec/60)%60);print("m ");print_u64(sec%60);println("s");}
else if(seq(cmd,"free")){print("heap total ");print_u64(heap_total_size());print(" used ");print_u64(heap_used_size());print(" free ");println("");print_u64(heap_free_size());print("pages total ");print_u64(pmm_total_pages());print(" free ");print_u64(pmm_free_pages());append_char('\n');}
else if(seq(cmd,"env")||seq(cmd,"printenv")){println("USER=iltd");println("HOME=/HOME");println("SHELL=/SYSTEM/ILTD-SHELL");println("PATH=/SYSTEM/BIN");println("HOSTNAME=iltd-pc");}
else if(seq(cmd,"which")||seq(cmd,"type")){if(!token(&p,a,sizeof(a)))println("missing command");else{print(a);println(": shell built-in or unavailable external program");}}
else if(seq(cmd,"true")){}
else if(seq(cmd,"false")){println("false: status 1 (exit status tracking not implemented)");}
else if(seq(cmd,"fatinfo")){if(!fat32_mounted())println("FAT32 not mounted");else{print("sectors=");print_u32(fat32_total_sectors());print(" free-clusters=");print_u32(fat32_free_clusters());append_char('\n');}}
else if(seq(cmd,"fatls")){if(!fat32_list_root(fat_cb,NULL))println("fatls: failed");}
else if(seq(cmd,"fatcat")){if(!token(&p,a,sizeof(a)))println("missing 8.3 file name");else{char buf[2049];size_t n;if(fat32_read_root_file(a,buf,2048,&n)){buf[n]=0;print(buf);append_char('\n');}else println("fatcat: failed");}}
else if(seq(cmd,"fatwrite")){if(!token(&p,a,sizeof(a)))println("usage: fatwrite NAME.TXT text");else{const char*text=skip(p);println(fat32_write_root_file(a,text,slen(text))?"saved to disk":"fatwrite: failed");}}
else if(seq(cmd,"diskinfo")){if(!ata_present())println("ATA disk offline");else{print("ATA disk online, sectors=");print_u32(ata_sector_count());append_char('\n');}}
else if(seq(cmd,"ps")){task_info_t list[SCHED_MAX_TASKS];size_t n=scheduler_snapshot(list,SCHED_MAX_TASKS);println("PID STATE PRIV TICKS NAME");for(size_t i=0;i<n;i++){print_u32(list[i].pid);append_char(' ');print(scheduler_state_name(list[i].state));append_char(' ');print_u32(list[i].privilege);append_char(' ');print_u64(list[i].runtime_ticks);append_char(' ');println(list[i].name);}}
else if(seq(cmd,"kill")){if(!token(&p,a,sizeof(a)))println("usage: kill PID");else println(scheduler_kill(parse_u32(a))?"task stopped":"kill failed");}
else if(seq(cmd,"sleep")){if(!token(&p,a,sizeof(a)))println("usage: sleep TICKS");else println(scheduler_sleep(scheduler_current_pid(),parse_u32(a))?"task sleeping":"sleep failed");}
else if(seq(cmd,"userinfo")){print(usermode_status());print(" demo-pid=");print_u32(usermode_demo_pid());append_char('\n');}
else if(seq(cmd,"beep")){speaker_beep(880,120);println("beep");}
else if(seq(cmd,"tone")){if(!token(&p,a,sizeof(a)))println("usage: tone HZ");else{speaker_tone(parse_u32(a));println("tone on; use mute");}}
else if(seq(cmd,"mute")){speaker_off();println("speaker off");}
else if(seq(cmd,"pci")||seq(cmd,"lspci")){for(uint16_t i=0;i<pci_device_count();i++){const pci_device_t*d=pci_device_at(i);print_u32(d->bus);append_char(':');print_u32(d->slot);append_char('.');print_u32(d->function);print(" vendor=");print_hex16(d->vendor);print(" device=");print_hex16(d->device);append_char('\n');}}
else if(seq(cmd,"netinfo")||seq(cmd,"ifconfig")||seq(cmd,"ip")){print(network_present()?"eth0: UP driver=":"eth0: DOWN driver=");print(network_driver());print(" io=");print_hex16(network_io_base());append_char('\n');}
else if(seq(cmd,"ping")){println("ping: Ethernet detection exists; ICMP/IP stack is not implemented yet");}
else if(seq(cmd,"sudo")||seq(cmd,"su")){println("Already running as ILTD system user (ring 0 shell model).");}
else if(seq(cmd,"apt")||seq(cmd,"apt-get")||seq(cmd,"dnf")||seq(cmd,"pacman")){unsupported(cmd,"no package manager or executable loader yet");}
else if(seq(cmd,"gcc")||seq(cmd,"clang")||seq(cmd,"make")){unsupported(cmd,"no native compiler toolchain inside ILTD OS yet");}
else if(seq(cmd,"chmod")||seq(cmd,"chown")){unsupported(cmd,"VFS permissions are not implemented");}
else if(seq(cmd,"mount")||seq(cmd,"umount")){unsupported(cmd,"FAT32 is mounted by the kernel at boot");}
else if(seq(cmd,"reboot")||seq(cmd,"shutdown")||seq(cmd,"poweroff")){println("Use the QEMU window controls; ACPI power control is not implemented yet.");}
else{print(cmd);println(": command not found. Type help");}
}

void shell_init(void){out_len=0;line_len=0;history_count=0;output[0]=0;line[0]=0;scopy(cwd,"/",sizeof(cwd));println("ILTD OS SHELL 0.22 - Linux-like command layer");println("Type help. Commands operate on the ILTD RAM VFS unless prefixed fat.");print("iltd:/ # ");}
void shell_handle_key(char c){if(c=='\r'||c=='\n'){append_char('\n');line[line_len]=0;history_add(line);execute();line_len=0;line[0]=0;print("iltd:");print(cwd);print(" # ");}else if(c=='\b'){if(line_len){line_len--;line[line_len]=0;if(out_len){out_len--;output[out_len]=0;}}}else if(c=='\t'){for(int i=0;i<4;i++)shell_handle_key(' ');}else if(c>=32&&c<=126&&line_len+1<LINE_CAP){line[line_len++]=c;line[line_len]=0;append_char(c);}}
const char*shell_buffer(void){return output;}
size_t shell_length(void){return out_len;}
