#include <dlfcn.h>
#include <linux/kvm.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <unistd.h>
/* Inject a real signal at the last userspace boundary before real KVM entry. */
int ioctl(int fd,unsigned long request,...) {
    va_list ap;va_start(ap,request);unsigned long arg=va_arg(ap,unsigned long);va_end(ap);
    int (*real_ioctl)(int,unsigned long,...)=dlsym(RTLD_NEXT,"ioctl");
    static int injected;
    if(request==KVM_RUN && !injected){injected=1;alarm(0);raise(SIGALRM);}
    return real_ioctl(fd,request,arg);
}
