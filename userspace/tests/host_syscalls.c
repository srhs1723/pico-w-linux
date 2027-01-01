/* SPDX-License-Identifier: MIT */
/* Host-only functional test adaptor. Never linked to target bFLT. */
#define _GNU_SOURCE
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>
static long translate(long n){
    switch(n){
    case 3:return SYS_read;case 4:return SYS_write;case 5:return SYS_open;
    case 6:return SYS_close;case 12:return SYS_chdir;case 20:return SYS_getpid;
    case 21:return SYS_mount;case 41:return SYS_dup;case 63:return SYS_dup2;case 114:return SYS_wait4;case 122:return SYS_uname;
    case 162:return SYS_nanosleep;case 183:return SYS_getcwd;case 217:return SYS_getdents64;
    default:return -1;
    }
}
static long result(long r){return r==-1?-errno:r;}
long sc3(long n,long a,long b,long c){
    long s=translate(n);if(s<0)return -ENOSYS;
    /* ARM O_DIRECTORY differs from x86. Keep the target ABI literal exact. */
    if(n==5 && (b&040000))b=(b&~040000L)|O_DIRECTORY;
    return result(syscall(s,a,b,c));
}
long sc5(long n,long a,long b,long c,long d,long e){
    long s=translate(n);if(s<0)return -ENOSYS;
    return result(syscall(s,a,b,c,d,e));
}
long spawn_exec(const char *p,char *const *av,char *const *ev){
    pid_t pid=fork();
    if(pid==0){execve(p,av,ev);_exit(127);}
    return result(pid);
}
extern int shell_main(int,char **);
int main(int argc,char **argv){return shell_main(argc,argv);}
