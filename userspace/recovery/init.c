/* SPDX-License-Identifier: MIT */
/*
 * Original minimal Linux user-space init/command shell for ARM EABI.
 * All storage is bounded and stack-local. It uses bona fide Linux syscalls;
 * this is NOT a bare-metal shell, emulator, RTOS, or implementation of Linux.
 * Linux ARMv6-M kernel support is an independent prerequisite.
 */
typedef unsigned long U;
typedef unsigned int uint;
typedef unsigned char uchar;
extern long sc3(long,long,long,long);
extern long sc5(long,long,long,long,long,long);
extern long spawn_exec(const char *,char *const *,char *const *);
#define A(x) ((long)(x))
#define S(n,a,b,c) sc3(n,A(a),A(b),A(c))
#define S5(n,a,b,c,d,e) sc5(n,A(a),A(b),A(c),A(d),A(e))
enum { NR_read=3, NR_write=4, NR_open=5, NR_close=6, NR_chdir=12,
       NR_getpid=20, NR_mount=21, NR_dup=41, NR_dup2=63, NR_wait4=114, NR_uname=122,
       NR_nanosleep=162, NR_getcwd=183, NR_getdents64=217 };
enum { O_DIRECTORY=040000, O_RDONLY=0, O_WRONLY=1, O_RDWR=2, O_CREAT=0100, O_TRUNC=01000, O_APPEND=02000, EINTR=4,
       LINE_CAP=128, ARG_CAP=12, IO_CAP=400 };
static uint length(const char *s) { const char *p=s; while(*p)++p; return (uint)(p-s); }
static int eq(const char *a,const char*b) { while(*a && *a==*b)++a,++b; return *a==*b; }
static int write_all(int fd,const char *p,uint n) {
    while(n){long r=S(NR_write,fd,p,n); if(r==-EINTR)continue;
        if(r<=0 || (U)r>n)return -1;
        p+=r;n-=(uint)r;}return 0;
}
static void out(const char *s){write_all(1,s,length(s));}
static void err(const char *s){write_all(2,s,length(s));}
static int ws(char c){ return c==' '||c=='\t'; }
/* Read one command (up to LINE_CAP-1 characters). Drain overflow before retry. */
static int read_line(char *line) {
    uint n=0;int overflow=0;
    for(;;){char c;long r=S(NR_read,0,&c,1);
        if(r==-EINTR)continue;
        if(r<=0){if(n&&!overflow){line[n]=0;return 1;}return r? -1:0;}
        if(c=='\n'||c=='\r'){line[n]=0;return overflow?-2:1;}
        if(c=='\0'){overflow=1;continue;}
        if(!overflow){if(n+1<LINE_CAP)line[n++]=c;else overflow=1;}
    }
}
/* Deliberately bounded shell grammar: words and quotes, ;/newline
 * sequencing, < > >> redirections. No expansion or pipelines. */
enum { WORD, INPUT, OUTPUT, APPEND };
static int split_one(const char **input,char *storage,char **argv,uchar *kind){
    const char *s=*input;char *d=storage;int argc=0;
    while(*s&&*s!=';'&&*s!='\n'){
        while(ws(*s)||*s=='\r')++s;
        if(!*s||*s==';'||*s=='\n')break;
        if(argc==ARG_CAP-1)return -1;
        if(*s=='<'||*s=='>'){
            int k=(*s++=='<')?INPUT:OUTPUT;
            if(k==OUTPUT&&*s=='>'){++s;k=APPEND;}
            kind[argc]=k;argv[argc++]=0;continue;
        }
        argv[argc]=d;kind[argc++]=WORD;char quote=0;
        for(;;){char c=*s;
            if(!c){if(quote)return -1;break;}
            if(!quote&&(ws(c)||c=='\r'||c=='\n'||c==';'||c=='<'||c=='>'))break;
            ++s;
            if(quote){
                if(c==quote){quote=0;continue;}
                if(c=='\\'&&quote=='"'){if(!*s)return -1;c=*s++;}
                *d++=c;continue;
            }
            if(c=='\''||c=='"'){quote=c;continue;}
            if(c=='\\'){if(!*s)return -1;c=*s++;}
            *d++=c;
        }
        *d++=0;
    }
    if(*s)++s;
    *input=s;argv[argc]=0;return argc;
}
static int cat(const char *path,char *b){
    long fd=path?S(NR_open,path,O_RDONLY,0):0;
    if(fd<0){err("open failed\n");return 1;}
    int status=0;
    for(;;){long n=S(NR_read,fd,b,IO_CAP);
        if(n==-EINTR)continue;
        if(n<=0){if(n<0){err("read failed\n");status=1;}break;}
        if((U)n>IO_CAP||write_all(1,b,(uint)n)<0){status=1;break;}}
    if(path)S(NR_close,fd,0,0);
    return status;
}
static int ls(const char *path,uchar *b){
    long fd=S(NR_open,path,O_RDONLY|O_DIRECTORY,0);
    if(fd<0){err("open failed\n");return 1;}
    int status=0;
    for(;;){long n=S(NR_getdents64,fd,b,IO_CAP);
        if(n==-EINTR)continue;
        if(n<=0){if(n<0){err("read failed\n");status=1;}break;}
        if((U)n>IO_CAP){status=1;break;}
        uint i=0;
        while(i<(uint)n){uint rem=(uint)n-i;
            if(rem<20){err("bad dirent\n");break;}
            uint len=b[i+16]|((uint)b[i+17]<<8);
            if(len<20||len>rem){err("bad dirent\n");break;}
            char *name=(char *)b+i+19;uint j=0;
            while(j<len-19 && name[j])++j;
            if(j==len-19){err("bad dirent\n");break;}
            write_all(1,name,j);out("\n");i+=len;}
        if(i!=(uint)n){status=1;break;}
    }S(NR_close,fd,0,0);return status;
}
static int pwd(char *b){long n=S(NR_getcwd,b,IO_CAP,0);
    if(n>0&&(U)n<=IO_CAP){write_all(1,b,(uint)n-1);out("\n");return 0;}
    err("pwd: unavailable\n");return 1;}
static int uname_cmd(char *scratch){char (*b)[65]=(void *)scratch;if(S(NR_uname,b,0,0)<0){err("uname: unavailable\n");return 1;}
    b[0][64]=b[2][64]=b[4][64]=0;out(b[0]);out(" ");out(b[2]);out(" ");out(b[4]);out("\n");return 0;}
static void sleep_one(void){long ts[2]={1,0};S(NR_nanosleep,ts,0,0);}
static int run(char **av){
    if(!av[0]||av[0][0]!='/'){err("run: absolute path required\n");return 2;}
    char * volatile ev[4];
    ev[0]=(char *)"PATH=/bin:/sbin";ev[1]=(char *)"HOME=/";
    ev[2]=(char *)"TERM=vt100";ev[3]=0;
    long p=spawn_exec(av[0],av,(char *const *)ev);if(p<0){err("run: vfork failed\n");return 1;}
    int st=0;long r;do{r=S5(NR_wait4,p,&st,0,0,0);}while(r==-EINTR);
    if(r<0 || st)err("run: child failed\n");
    if(r<0)return 1;
    return (st&127)?128+(st&127):(int)(((unsigned)st>>8)&255);
}
static int command(int n,char **av,int pid,char *scratch){
    if(eq(av[0],"help"))out("help echo pwd cd ls cat uname mem run /path [args] sh exit\n");
    else if(eq(av[0],"echo")){for(int i=1;i<n;++i){if(i>1)out(" ");out(av[i]);}out("\n");}
    else if(eq(av[0],"pwd"))return pwd(scratch);
    else if(eq(av[0],"cd")){if(n>2||S(NR_chdir,n==2?av[1]:"/",0,0)<0){err("cd: failed\n");return 1;}}
    else if(eq(av[0],"ls")){if(n>2){err("usage: ls [DIR]\n");return 2;}return ls(n==2?av[1]:".",(uchar *)scratch);}
    else if(eq(av[0],"cat")){if(n>2){err("usage: cat [FILE]\n");return 2;}return cat(n==2?av[1]:0,scratch);}
    else if(eq(av[0],"uname"))return uname_cmd(scratch);
    else if(eq(av[0],"mem"))return cat("/proc/meminfo",scratch);
    else if(eq(av[0],"exit")){if(pid==1){err("PID 1 stays running\n");return 1;}return -2;}
    else if(eq(av[0],"run"))return run(av+1);
    else if(eq(av[0],"sh")){av[0]="/bin/sh";return run(av);}
    else if(av[0][0]=='/')return run(av);
    else {err("not found (help)\n");return 127;}
    return 0;
}
static int redirect(const char *path,int fd,int flags){
    int saved=S(NR_dup,fd,0,0);
    if(saved<0)return -1;
    int f=S(NR_open,path,flags,0666);
    if(f<0){S(NR_close,saved,0,0);return -1;}
    int rc=S(NR_dup2,f,fd,0);
    S(NR_close,f,0,0);
    if(rc<0){S(NR_close,saved,0,0);return -1;}
    return saved;
}
static void restore(int saved,int fd){
    if(saved>=0){S(NR_dup2,saved,fd,0);S(NR_close,saved,0,0);}
}
/* Validate all tokens before opening any file. No background jobs. */
static int sequence(const char *s,int pid){
    int status=0;
    while(*s){
        union {U align;char words[400];} u;char *av[ARG_CAP];uchar kind[ARG_CAP];
        int n=split_one(&s,u.words,av,kind);
        if(n<0){err("parse error\n");return 2;}
        if(!n)continue;
        const char *input=0,*output=0;int append=0,m=0;
        for(int i=0;i<n;++i){
            if(kind[i]==WORD){av[m++]=av[i];continue;}
            uchar k=kind[i];
            if(i+1==n||kind[i+1]!=WORD||(k==INPUT?input:output)){
                err("bad redirection\n");return 2;
            }
            if(k==INPUT)input=av[++i];
            else {output=av[++i];append=k==APPEND;}
        }
        av[m]=0;if(!m){err("missing command\n");return 2;}
        int save0=-1,save1=-1;
        if(input&&(save0=redirect(input,0,O_RDONLY))<0){err("redirect failed\n");status=1;continue;}
        if(output&&(save1=redirect(output,1,O_WRONLY|O_CREAT|(append?O_APPEND:O_TRUNC)))<0){
            restore(save0,0);err("redirect failed\n");status=1;continue;
        }
        /* cat/ls open their path before overwriting current token storage;
         * other scratch users have no path args. The raw remaining script
         * is separate. No current token is needed after dispatch. */
        status=command(m,av,pid,u.words);
        restore(save1,1);restore(save0,0);
        if(status==-2)return status;
    }
    return status;
}
int shell_main(int argc,char **argv){
    int pid=(int)S(NR_getpid,0,0,0);
    if(pid!=1&&argc>1){
        if(argc!=3||!eq(argv[1],"-c")||length(argv[2])>=LINE_CAP){
            err("usage: sh [-c COMMANDS]\n");return 2;
        }
        int status=sequence(argv[2],pid);
        return status==-2?0:status;
    }
    if(pid==1){
        for(int fd=0;fd<3;++fd){long r=S(NR_open,"/dev/console",O_RDWR,0);
            if(r>=3)S(NR_close,r,0,0);
            if(r<0)break;}
        long r=S5(NR_mount,"proc","/proc","proc",0,0);
        if(r<0)err("init: /proc unavailable\n");
    }
    out("Planetesimals tiny Linux init shell\n");
    
    char line[LINE_CAP];
    for(;;){
        if(pid==1)while(S5(NR_wait4,-1,0,1,0,0)>0){}
        out("pico# ");int rc=read_line(line);
        if(rc<=0){if(rc==-2){err("line too long\n");continue;}
            if(pid!=1)return 0;
            sleep_one();continue;}
        int status=sequence(line,pid);
        if(status==-2)return 0;
    }
}
