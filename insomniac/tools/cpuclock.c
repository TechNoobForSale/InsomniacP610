/* Measures the real clock of every CPU core with a chain of additions that
 * each need the result of the one before: exactly one per cycle. */
#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}

#define A8 "add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n add x9,x9,#1\n"
#define A64 A8 A8 A8 A8 A8 A8 A8 A8
#define A256 A64 A64 A64 A64
/* 1024 additions per turn, the loop's own two instructions run beside them */
static void chain(unsigned long turns){
	__asm__ volatile("1:\n" A256 A256 A256 A256 "subs %0,%0,#1\n b.ne 1b\n":"+r"(turns)::"x9","cc");
}

static long rd(int cpu,const char*f){char p[128];long v=0;snprintf(p,sizeof p,"/sys/devices/system/cpu/cpu%d/cpufreq/%s",cpu,f);
	FILE*h=fopen(p,"r");if(!h)return 0;if(fscanf(h,"%ld",&v)!=1)v=0;fclose(h);return v;}

int main(int c,char**v)
{
	int first=c>1?atoi(v[1]):0,last=c>1?first:7;
	printf("cpu | max set | speed set | real MHz\n");
	for(int cpu=first;cpu<=last;cpu++){
		cpu_set_t s;CPU_ZERO(&s);CPU_SET(cpu,&s);
		if(sched_setaffinity(0,sizeof s,&s)){printf("%3d | off\n",cpu);continue;}
		double e=now()+0.4;while(now()<e)chain(200);	/* speeds the core up */
		double best=0;
		/* best of 20 slices of about 10 ms: other work only makes a slice slower */
		for(int i=0;i<20;i++){double t=now();chain(20000);t=now()-t;double m=20000*1024.0/t/1e6;if(m>best)best=m;}
		printf("%3d | %7ld | %9ld | %8.0f\n",cpu,rd(cpu,"scaling_max_freq")/1000,rd(cpu,"scaling_cur_freq")/1000,best);
		fflush(stdout);
	}
	return 0;
}
