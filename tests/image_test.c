/* Loads the linked Symbian program (the ELF file made just before elf2e32) at its own addresses and
   calls its decoder. Only the two memory hooks are replaced. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <elf.h>
#include <sys/mman.h>
#include "../codec/e72codec.h"
static unsigned char* rd(const char* p, long* n){ FILE* f=fopen(p,"rb"); if(!f){perror(p);exit(1);} fseek(f,0,2); *n=ftell(f); rewind(f); unsigned char* b=malloc(*n+64); fread(b,1,*n,f); memset(b+*n,0,64); fclose(f); return b; }
static void* ha(unsigned n){ return malloc(n); }
static void hf(void* p){ free(p); }
static unsigned char* e; static Elf32_Shdr* sh; static int shn;
static unsigned sym(const char* w){ for(int i=0;i<shn;i++) if(sh[i].sh_type==SHT_SYMTAB){ Elf32_Sym* s=(void*)(e+sh[i].sh_offset); char* str=(char*)e+sh[sh[i].sh_link].sh_offset; for(unsigned k=0;k<sh[i].sh_size/sizeof *s;k++) if(!strcmp(str+s[k].st_name,w)) return s[k].st_value; } printf("no symbol %s\n",w); exit(1); }
static void hook(const char* w, void* f){ static unsigned* t; if(!t) t=mmap((void*)0x300000,4096,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0);
  unsigned* p=(unsigned*)sym(w); t[0]=0xe51ff004; t[1]=(unsigned)f; p[0]=0xea000000|((((int)t-(int)p-8)>>2)&0xffffff); t+=2; }
int main(int c,char** v){ setvbuf(stdout,0,_IONBF,0); (void)c; long n; e=rd(v[1],&n); Elf32_Ehdr* h=(void*)e; Elf32_Phdr* ph=(void*)(e+h->e_phoff); sh=(void*)(e+h->e_shoff); shn=h->e_shnum;
  for(int i=0;i<h->e_phnum;i++) if(ph[i].p_type==PT_LOAD){ unsigned a=ph[i].p_vaddr&~4095u, z=(ph[i].p_vaddr+ph[i].p_memsz+4095)&~4095u; void* m=mmap((void*)a,z-a,7,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0); if(m!=(void*)a){perror("mmap");return 1;} memcpy((void*)ph[i].p_vaddr,e+ph[i].p_offset,ph[i].p_filesz); printf("segment %08x size %x\n",ph[i].p_vaddr,ph[i].p_memsz); }
  /* the relocations elf2e32 turns into Symbian ones; the program stays at its linked address */
  { int nr=0, ext=0; for(int i=0;i<shn;i++) if(sh[i].sh_type==SHT_REL && (sh[i].sh_link && sh[sh[i].sh_link].sh_type==SHT_DYNSYM)){ Elf32_Rel* r=(void*)(e+sh[i].sh_offset); Elf32_Sym* ds=(void*)(e+sh[sh[i].sh_link].sh_offset);
      for(unsigned q=0;q<sh[i].sh_size/8;q++){ int t=r[q].r_info&255; Elf32_Sym* y=ds+(r[q].r_info>>8); unsigned* w=(unsigned*)r[q].r_offset; if(t==0||t==23) continue; if(t==22||t==21){ *w=y->st_shndx?y->st_value:0xdead0000; continue; } if(t!=2){printf("reloc %d\n",t);return 1;} if((r[q].r_info>>8) && !y->st_shndx){ ext++; continue; } if(r[q].r_info>>8) *w+=y->st_value; nr++; } } printf("%d relocations, %d to other libraries\n",nr,ext); }
  hook("e72_hook_alloc",ha); hook("e72_hook_free",hf);
  /* input made by dump: avcC length+data, then size,pts,data ... */
  long m; unsigned char* d=rd(v[2],&m); unsigned k=*(unsigned*)d; FILE* o=fopen(v[3],"wb");
  if(v[4][0]=='v'){ E72Video*(*op)(const unsigned char*,int)=(void*)sym("e72v_open"); int(*de)(E72Video*,const unsigned char*,int,int,E72Frame*)=(void*)sym("e72v_decode"); void(*bl)(const E72Frame*,unsigned int*,int,int,int)=(void*)sym("e72_blit32"); void(*cl)(E72Video*)=(void*)sym("e72v_close");
    E72Video* x=op(d+4,k); if(!x){puts("open failed");return 1;} E72Frame f; int cnt=0; unsigned p=4+k; static unsigned rgb[320*240]; unsigned char* b=malloc(1<<20);
    for(;;){ int r; if(p+8<=m){ unsigned s=*(unsigned*)memcpy(b,d+p,4), t; memcpy(&t,d+p+4,4); memcpy(b,d+p+8,s); memset(b+s,0,64); r=de(x,b,s,t,&f); p+=8+s; } else { r=de(x,0,0,0,&f); if(r<=0)break; }
      if(r==1){ cnt++; for(int y=0;y<f.height;y++)fwrite(f.y+y*f.ystride,1,f.width,o); for(int y=0;y<f.height/2;y++)fwrite(f.u+y*f.cstride,1,f.width/2,o); for(int y=0;y<f.height/2;y++)fwrite(f.v+y*f.cstride,1,f.width/2,o); if(cnt==60&&v[5]){ bl(&f,rgb,320*4,320,180); FILE* q=fopen(v[5],"wb"); fprintf(q,"P6 320 180 255\n"); for(int i=0;i<320*180;i++){ fputc(rgb[i]>>16,q); fputc(rgb[i]>>8,q); fputc(rgb[i],q);} fclose(q);} } }
    printf("decoded %d pictures %dx%d\n",cnt,f.width,f.height); cl(x);
  } else { E72Audio*(*op)(const unsigned char*,int)=(void*)sym("e72a_open"); int(*de)(E72Audio*,const unsigned char*,int,short*,int*)=(void*)sym("e72a_decode"); E72Audio* x=op(d+4,k); if(!x){puts("open failed");return 1;} short pcm[4096]; int rate=0; long tot=0; unsigned p=4+k; unsigned char* b=malloc(1<<20);
    while(p+8<=m){ unsigned s; memcpy(&s,d+p,4); memcpy(b,d+p+8,s); memset(b+s,0,64); int r=de(x,b,s,pcm,&rate); if(r>0){fwrite(pcm,4,r,o); tot+=r;} p+=8+s; } printf("decoded %ld samples at %d Hz\n",tot,rate); }
  fclose(o); return 0; }
