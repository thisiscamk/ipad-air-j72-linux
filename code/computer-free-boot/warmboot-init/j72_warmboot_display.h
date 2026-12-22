/* J72 A7 warm display diagnostic. Every MMIO operation and poll is bounded. */
#define V157_DP 0x206500000ULL
#define V157_TG 0x206300000ULL
#define V157_ADBE 0x206200000ULL
#define V157_DITHER 0x2063c0000ULL
#define V157_FB 0x83d200000ULL
static int v157_error;
static uint32_t v157_last_int_sta, v157_last_aux_sta;
static uint32_t v157_read(uint64_t pa)
{
    uint32_t v = 0;
    int rc = mmio_rd32(pa, &v);
    if (rc < 0 && !v157_error) v157_error = rc;
    return v;
}
static void v157_write(uint64_t pa, uint32_t v)
{
    int rc = mmio_wr32(pa, v, 0, 0);
    if (rc < 0 && !v157_error) v157_error = rc;
}
static void v157_or(uint64_t pa, uint32_t bits) { v157_write(pa, v157_read(pa) | bits); }
static void v157_and(uint64_t pa, uint32_t bits) { v157_write(pa, v157_read(pa) & bits); }
static void v157_usleep(long us)
{
    struct timespec ts = { us / 1000000L, (us % 1000000L) * 1000L };
    sc2(SYS_nanosleep, (long)&ts, 0);
}
static int v157_poll(uint64_t pa, uint32_t mask, uint32_t want, unsigned count, long delay_us)
{
    for (unsigned i = 0; i < count && !v157_error; i++) {
        if ((v157_read(pa) & mask) == want) return 0;
        if (delay_us) v157_usleep(delay_us);
    }
    return v157_error ? v157_error : -110;
}
static void v157_reg(int fd, uint64_t pa)
{
    uint32_t v = v157_read(pa);
    wputs(fd, "V157_REG pa="); wput_hex64(fd, pa, 10);
    wputs(fd, " val="); wput_hex64(fd, v, 8);
    wputs(fd, " rc="); wput_int(fd, v157_error); wputs(fd, "\r\n");
}
static void v157_dump_range(int fd, uint64_t first, uint64_t last)
{
    for (uint64_t pa = first; pa <= last && !v157_error; pa += 4) v157_reg(fd, pa);
}
static void v157_disp_dump(int fd)
{
    static const uint64_t regs[] = {
        0x20e020038ULL,0x20e0201a8ULL,0x20e0201b0ULL,0x20e0201c0ULL,
        0x20e000000ULL,0x20e001000ULL,0x20e002000ULL,0x20e003000ULL,0x20e004000ULL,0x20e005000ULL,
        0x20e02a000ULL,0x20e02a010ULL,0x20e02a020ULL,0x20e02a100ULL,
        0x206000008ULL,0x20600001cULL,0x206100014ULL,0x206101000ULL,0x20e30005cULL,
        0x206201028ULL,0x20620102cULL,0x206201030ULL,0x206201034ULL,0x206201038ULL,
        0x20620104cULL,0x206201054ULL,0x20620105cULL,0x206201068ULL,0x20620203cULL,0x206202040ULL,
        0x20620205cULL,0x206202060ULL,0x206202064ULL,0x206204040ULL,0x206204044ULL,
        0x206204048ULL,0x206204050ULL,0x206204058ULL,0x20620405cULL,0x206204088ULL,
        0x206204090ULL,0x206300004ULL,0x20630000cULL,0x206300010ULL,0x206300014ULL,
        0x206300018ULL,0x20630001cULL,0x206300020ULL,0x206300024ULL,
        0x206300400ULL,0x206300500ULL,0x206301000ULL,0x206301018ULL,
        0x206301030ULL,0x20630103cULL,0x206301200ULL,0x206301600ULL,
        0x206203050ULL,0x2063c0004ULL,
        0x2063c0084ULL,0x20e200010ULL,0x20e200014ULL
    };
    static const uint16_t dp[] = {0x10,0x18,0x1c,0x20,0x24,0x3c,0x44,0x370,0x374,0x378,0x37c,
       0x3c4,0x3dc,0x600,0x604,0x608,0x60c,0x640,0x680,0x684,0x688,0x68c,0x690,
       0x694,0x698,0x69c,0x6c0,0x71c,0x720,0x724,0x780,0x800};
    v157_error = 0;
    wputs(fd,"V157_DISP_DUMP_BEGIN\r\n");
    for (unsigned i=0;i<sizeof(regs)/sizeof(regs[0]) && !v157_error;i++) v157_reg(fd,regs[i]);
    v157_dump_range(fd,0x20e010000ULL,0x20e01007cULL);
    v157_dump_range(fd,0x20e010080ULL,0x20e0100b8ULL);
    v157_dump_range(fd,0x20e010200ULL,0x20e010240ULL);
    v157_dump_range(fd,0x20e010300ULL,0x20e010310ULL);
    for(uint64_t pa=0x20e011000ULL;pa<=0x20e015000ULL;pa+=0x1000)
        v157_dump_range(fd,pa,pa+8);
    v157_dump_range(fd,0x20e0201a8ULL,0x20e0201d0ULL);
    for (unsigned i=0;i<sizeof(dp)/sizeof(dp[0]) && !v157_error;i++) v157_reg(fd,V157_DP+dp[i]);
    v157_dump_range(fd,V157_DP+0x48,V157_DP+0x84);
    v157_dump_range(fd,V157_DP+0x90,V157_DP+0xcc);
    long d = sc4(SYS_openat,AT_FDCWD,(long)"/sys/class/backlight",O_RDONLY|O_DIRECTORY,0);
    if (d >= 0) {
        char buf[1024]; long n=sc3(SYS_getdents64,d,(long)buf,sizeof(buf));
        if(n>0) for(long p=0;p<n;) {
            struct linux_dirent64 *e=(struct linux_dirent64 *)(buf+p);
            if(!e->d_reclen || p+e->d_reclen>n) break;
            if(e->d_name[0]!='.') {
                char path[160]="/sys/class/backlight/";
                sappend(path,e->d_name,sizeof(path));
                wputs(fd,"V157_BACKLIGHT path=");wputs(fd,path);wputs(fd,"\r\n");
                char f[192]; const char *names[]={"brightness","actual_brightness","bl_power"};
                for(unsigned j=0;j<3;j++){scopy(f,path,sizeof(f));sappend(f,"/",sizeof(f));sappend(f,names[j],sizeof(f));dump_file(fd,f,0);}
            }
            p+=e->d_reclen;
        }
        sc1(SYS_close,d);
    }
    long m=sc4(SYS_openat,AT_FDCWD,(long)"/dev/mem",O_RDONLY|O_SYNC,0);
    if(m>=0){
        long p=sc6(SYS_mmap,0,65536,PROT_READ,MAP_SHARED,m,V157_FB);
        if(p>=0 || p<=-4096){
            volatile uint32_t *px=(volatile uint32_t *)p; unsigned nz=0,found=0;uint32_t first[4]={0,0,0,0};
            for(unsigned i=0;i<16384;i++)if(px[i]){nz++;if(found<4)first[found++]=px[i];}
            wputs(fd,"V157_FB nonzero=");wput_int(fd,nz);
            for(unsigned i=0;i<4;i++){wputs(fd," p=");wput_hex64(fd,first[i],8);}wputs(fd,"\r\n");
            sc2(SYS_munmap,p,65536);
        }else if(!v157_error)v157_error=(int)p;
        sc1(SYS_close,m);
    }else if(!v157_error)v157_error=(int)m;
    wputs(fd,"V157_DISP_DUMP_END rc=");wput_int(fd,v157_error);wputs(fd,"\r\n");
}
static int v157_aux(uint32_t addr,uint8_t *buf,unsigned len,int write)
{
    if(!len || len>16 || v157_error)return -22;
    int rc=-71;
    for(unsigned attempt=0;attempt<5 && !v157_error;attempt++){
        if(attempt)v157_usleep(5000);
        v157_or(V157_DP+0x3dc,3);
        v157_or(V157_DP+0x3f8,3);
        v157_write(V157_DP+0x790,0x80);
        v157_write(V157_DP+0x798,addr&255);
        v157_write(V157_DP+0x79c,(addr>>8)&255);
        v157_write(V157_DP+0x7a0,(addr>>16)&15);
        if(write)for(unsigned i=0;i<len;i++)v157_write(V157_DP+0x7c0+4*i,buf[i]);
        v157_write(V157_DP+0x794,((len-1)<<4)|(write?8:9));
        v157_or(V157_DP+0x7a4,1);
        uint32_t sta=0,aux_sta=0;
        for(unsigned i=0;i<500 && !v157_error;i++){
            sta=v157_read(V157_DP+0x3dc);
            if(sta&3)break;
            v157_usleep(100);
        }
        if(sta&3)v157_write(V157_DP+0x3dc,sta&3);
        if(!(sta&3)){
            v157_and(V157_DP+0x7a4,~1U);
            v157_last_int_sta=sta;
            v157_last_aux_sta=v157_read(V157_DP+0x780)&15;
            rc=-110;break;
        }
        unsigned i=0;
        for(;i<500 && !v157_error;i++){
            if(!(v157_read(V157_DP+0x7a4)&1))break;
            v157_usleep(100);
        }
        if(i==500){
            v157_and(V157_DP+0x7a4,~1U);
            v157_last_int_sta=sta;
            v157_last_aux_sta=v157_read(V157_DP+0x780)&15;
            rc=-110;break;
        }
        aux_sta=v157_read(V157_DP+0x780)&15;
        v157_last_int_sta=sta;v157_last_aux_sta=aux_sta;
        if(!(sta&1) && (sta&2)){
            if(!write)for(unsigned j=0;j<len;j++)buf[j]=(uint8_t)v157_read(V157_DP+0x7c0+4*j);
            v157_or(V157_DP+0x3dc,3);
            v157_and(V157_DP+0x3f8,~3U);
            return v157_error;
        }
        if((sta&1) && aux_sta==4)continue;
        rc=-71;break;
    }
    v157_or(V157_DP+0x3dc,3);
    v157_and(V157_DP+0x3f8,~3U);
    return v157_error?v157_error:rc;
}
static void v157_hexbytes(int fd,const uint8_t *p,unsigned n)
{
    static const char hex[]="0123456789abcdef";
    char out[32];
    if(n>sizeof(out)/2)return;
    for(unsigned i=0;i<n;i++){out[2*i]=hex[p[i]>>4];out[2*i+1]=hex[p[i]&15];}
    write_all(fd,out,n*2);
}
static int v157_stage1(int fd)
{
    const uint64_t ps[]={0x20e0201a8ULL,0x20e0201b0ULL,0x20e0201c0ULL,0x20e020038ULL};
    const uint64_t br[]={0x206000008ULL,0x20600001cULL,0x206100014ULL,0x206101000ULL};
    const uint32_t bv[]={0x1e18,0x80010c04,0x80010004,0xc00f000f};
    uint32_t before[4],after[4],pb[4],pa[4];int rc=0;
    for(unsigned i=0;i<4;i++){
        pb[i]=v157_read(ps[i]);
        if(((pb[i]>>4)&15)!=15){v157_write(ps[i],(pb[i]&~15U)|15U);if(!rc)rc=v157_poll(ps[i],0xf0,0xf0,10,1000);}
        pa[i]=v157_read(ps[i]);
        before[i]=v157_read(br[i]);v157_write(br[i],bv[i]);after[i]=v157_read(br[i]);
    }
    wputs(fd,"V157_STAGE1_BRIDGES rc=");wput_int(fd,rc?rc:v157_error);
    for(unsigned i=0;i<4;i++){
        wputs(fd," ps");wput_int(fd,i);wputs(fd,"=");wput_hex64(fd,pb[i],8);wputs(fd,">");wput_hex64(fd,pa[i],8);
        wputs(fd," br");wput_int(fd,i);wputs(fd,"=");wput_hex64(fd,before[i],8);wputs(fd,">");wput_hex64(fd,after[i],8);
    }wputs(fd,"\r\n");return rc?rc:v157_error;
}
static int v157_stage2(int fd)
{
    uint32_t before=v157_read(0x20e30005cULL);
    v157_write(0x20e30005cULL,(before&~15U)|3U);
    uint32_t after=v157_read(0x20e30005cULL);msleep(100);
    wputs(fd,"V157_STAGE2_LCD_LDO before=");wput_hex64(fd,before,8);
    wputs(fd," after=");wput_hex64(fd,after,8);wputs(fd," rc=");wput_int(fd,v157_error);wputs(fd,"\r\n");
    return v157_error;
}
static int v157_stage3(int fd,int *lock,int *hpd,int *aux_ok)
{
    const uint32_t init[]={0x30,0x0d,0x80,0x7b};
    for(unsigned i=0;i<4;i++)v157_write(V157_DP+0x370+4*i,init[i]);
    for(unsigned i=0;i<4;i++){v157_usleep(10);v157_write(V157_DP+0x68c+4*i,0);}
    v157_and(V157_DP+0x370,~8U);
    const uint16_t irq[]={0x3e0,0x3ec,0x3f8};for(unsigned i=0;i<3;i++)v157_write(V157_DP+irq[i],0);
    const uint16_t clr[]={0x3c4,0x3d0,0x3dc};for(unsigned i=0;i<3;i++)v157_write(V157_DP+clr[i],0xff);
    v157_write(V157_DP+0x904,0);v157_and(V157_DP+0x18,~1U);
    v157_write(V157_DP+0x720,0);v157_write(V157_DP+0x720,0x4f);v157_write(V157_DP+0x3c4,0x40);
    v157_and(V157_DP+0x6c0,~12U);
    int rc=v157_poll(V157_DP+0x6c0,0x10,0x10,50,1000);
    v157_and(V157_DP+0x71c,~0x80U);
    if(!rc)rc=v157_poll(V157_DP+0x6c0,0x10,0x10,50,1000);
    *lock=(v157_read(V157_DP+0x6c0)&0x10)!=0;
    v157_and(V157_DP+0x1c,~7U);v157_or(V157_DP+0x1c,4);
    v157_write(V157_DP+0x788,0x80);v157_write(V157_DP+0x390,0x507);v157_and(V157_DP+0x1c,~4U);
    int hr=v157_poll(V157_DP+0x608,0x40,0x40,50,10000);
    *hpd=(v157_read(V157_DP+0x608)&0x40)!=0;
    uint8_t cap[16]={0};int ar=(!rc&&!hr)?v157_aux(0,cap,16,0):-110;
    *aux_ok=(ar==0 && cap[0]!=0);
    wputs(fd,"V157_STAGE3_DP_AUX pll_lock=");wput_int(fd,*lock);wputs(fd," hpd=");wput_int(fd,*hpd);
    wputs(fd," aux_rc=");wput_int(fd,ar);wputs(fd," aux_ok=");wput_int(fd,*aux_ok);
    wputs(fd," int_sta=");wput_hex64(fd,v157_last_int_sta,8);
    wputs(fd," aux_sta=");wput_hex64(fd,v157_last_aux_sta,8);
    wputs(fd," dpcd0=");v157_hexbytes(fd,cap,16);
    wputs(fd," rc=");wput_int(fd,rc?rc:hr?hr:v157_error);wputs(fd,"\r\n");
    return rc?rc:hr?hr:ar?ar:v157_error;
}
static int v157_stage4(int fd,int *trained)
{
    v157_write(V157_DP+0x680,6);v157_write(V157_DP+0x3c4,0x40);
    v157_and(V157_DP+0x6c0,~12U);v157_write(V157_DP+0x71c,0x1d);
    int rc=v157_poll(V157_DP+0x6c0,0x10,0x10,50,1000);
    v157_or(V157_DP+0x1c,3);v157_or(V157_DP+0x724,0x20);
    v157_write(V157_DP+0x720,0x40);v157_write(V157_DP+0x684,4);v157_usleep(100);
    v157_and(V157_DP+0x724,~0x20U);v157_and(V157_DP+0x1c,~0x83U);
    for(unsigned i=0;i<4;i++)v157_write(V157_DP+0x68c+4*i,0x3c);
    v157_write(V157_DP+0x69c,1);v157_or(V157_DP+0x60c,8);
    uint8_t a[5]={1,0,0,0,0};
    if(!rc)rc=v157_aux(0x600,a,1,1);
    if(!rc)rc=v157_aux(0x10a,a,1,1);
    a[0]=0;if(!rc)rc=v157_aux(0x107,a,1,1);
    a[0]=6;a[1]=0x84;if(!rc)rc=v157_aux(0x100,a,2,1);
    a[0]=0x21;a[1]=a[2]=a[3]=a[4]=0;v157_write(V157_DP+0x688,0x221);
    if(!rc)rc=v157_aux(0x102,a,5,1);v157_usleep(1500);
    a[0]=0x22;v157_write(V157_DP+0x688,0x222);
    if(!rc)rc=v157_aux(0x102,a,5,1);v157_usleep(1500);
    a[0]=0;v157_write(V157_DP+0x688,0x200);
    if(!rc)rc=v157_aux(0x102,a,1,1);
    uint8_t st[6]={0},st2[6]={0};int retried=0;
    if(!rc)rc=v157_aux(0x202,st,6,0);
    *trained=!rc && (st[0]&0x77)==0x77 && (st[1]&0x77)==0x77 && (st[2]&1);
    if(!rc && !*trained){
        retried=1;
        a[0]=0x21;a[1]=a[2]=a[3]=a[4]=0;
        v157_write(V157_DP+0x688,0x221);
        rc=v157_aux(0x102,a,5,1);v157_usleep(5000);
        a[0]=0x22;v157_write(V157_DP+0x688,0x222);
        if(!rc)rc=v157_aux(0x102,a,5,1);v157_usleep(5000);
        a[0]=0;v157_write(V157_DP+0x688,0x200);
        if(!rc)rc=v157_aux(0x102,a,1,1);
        if(!rc)rc=v157_aux(0x202,st2,6,0);
        *trained=!rc && (st2[0]&0x77)==0x77 && (st2[1]&0x77)==0x77 && (st2[2]&1);
    }
    wputs(fd,"V157_STAGE4_TRAIN aux_rc=");wput_int(fd,rc);wputs(fd," st=");v157_hexbytes(fd,st,6);
    wputs(fd," retried=");wput_int(fd,retried);
    if(retried){wputs(fd," st2=");v157_hexbytes(fd,st2,6);}
    wputs(fd," trained=");wput_int(fd,*trained);
    wputs(fd," int_sta=");wput_hex64(fd,v157_last_int_sta,8);
    wputs(fd," aux_sta=");wput_hex64(fd,v157_last_aux_sta,8);
    wputs(fd,"\r\n");return rc?rc:v157_error;
}
static int v157_stage5(int fd,uint32_t *frame0,uint32_t *frame1,uint32_t *tg,uint32_t *dpclk,uint32_t *vtotal,uint32_t *htotal)
{
    const uint32_t tvals[]={ (2048U<<16)|1536U,(7U<<16)|14U,(1U<<16)|15U,(3U<<16)|54U,0xf0000U,(6U<<16)|1U,0};
    *frame0=v157_read(V157_ADBE+0x1034);
    for(unsigned i=0;i<7;i++)v157_write(V157_TG+0xc+4*i,tvals[i]);
    v157_or(V157_TG+4,0x08000000);v157_or(V157_TG+4,0x04000000);v157_or(V157_TG+4,0x01000000);
    v157_write(V157_DITHER+0x84,0x20000000);v157_write(V157_DITHER+4,0x2042);
    v157_or(V157_TG+4,0x70000000);
    for(unsigned i=0;i<=64U;i++){
        uint32_t v0=(i*2U)*65535U/128U;
        uint32_t v1=i<64U?((i*2U+1U)*65535U/128U):65535U;
        uint32_t w=(v0&0xffffU)|((v1&0xffffU)<<16);
        v157_write(V157_TG+0x400U+4U*i,w);
        v157_write(V157_TG+0x800U+4U*i,w);
        v157_write(V157_TG+0xc00U+4U*i,w);
    }
    for(unsigned i=0;i<15U;i++)
        v157_write(V157_TG+0x1000U+4U*i,(i==0U||i==6U||i==12U)?0x1000U:0U);
    for(unsigned i=0;i<=256U;i++){
        uint32_t v0=(i*2U)*1023U/512U;
        uint32_t v1=i<256U?((i*2U+1U)*1023U/512U):1023U;
        uint32_t w=(v0&0x3ffU)|((v1&0x3ffU)<<16);
        v157_write(V157_TG+0x1200U+4U*i,w);
        v157_write(V157_TG+0x2200U+4U*i,w);
        v157_write(V157_TG+0x3200U+4U*i,w);
    }
    v157_write(V157_TG+0x103cU,0x00ccccccU);
    v157_or(V157_TG+4U,0x00f00000U);
    v157_or(V157_TG+4U,0x0000c000U);
    v157_write(V157_ADBE+0x104c,1);v157_write(V157_ADBE+0x1030,(1536U<<16)|2048U);
    v157_write(V157_ADBE+0x205c,0x070807f8);v157_write(V157_ADBE+0x2060,0x03e805dc);
    v157_write(V157_ADBE+0x105c,0x57800007);
    v157_write(V157_ADBE+0x2068,0x1000);v157_write(V157_ADBE+0x2078,0x1000);v157_write(V157_ADBE+0x2088,0x1000);
    v157_write(V157_ADBE+0x4048,2);v157_write(V157_ADBE+0x403c,(v157_read(V157_ADBE+0x403c)&0x700)|0x73);
    v157_write(V157_ADBE+0x5048,2);v157_write(V157_ADBE+0x503c,(v157_read(V157_ADBE+0x503c)&0x700)|0x73);
    v157_write(V157_ADBE+0x1068U,2U);v157_write(V157_ADBE+0x106cU,2U);
    for(unsigned i=0;i<3U;i++){
        uint64_t q=V157_ADBE+0x3050U+4U*i;
        v157_write(q,(v157_read(q)&0x700U)|0x39U);
        v157_write(V157_ADBE+0x3088U+4U*i,1U);
    }
    v157_write(V157_ADBE+0x1054,0x00200101);v157_write(V157_ADBE+0x2064,0xbff00000);
    v157_write(V157_ADBE+0x203c,0);v157_write(V157_ADBE+0x4040,0x001);
    v157_write(V157_ADBE+0x4044,0x3d200000);
    v157_write(V157_ADBE+0x4048,(v157_read(V157_ADBE+0x4048)&0x3f)|6144);
    v157_write(V157_ADBE+0x404c,0);v157_write(V157_ADBE+0x4050,(1536U<<16)|2048U);
    v157_write(V157_ADBE+0x4054,0);v157_write(V157_ADBE+0x4058,(1536U<<16)|2048U);
    v157_write(V157_ADBE+0x405c,1);v157_write(V157_ADBE+0x4060,0);v157_write(V157_ADBE+0x4070,(1536U<<16)|2048U);
    v157_write(V157_ADBE+0x4080,0);v157_write(V157_ADBE+0x4084,0);v157_write(V157_ADBE+0x4088,0x100000);
    v157_write(V157_ADBE+0x408c,0x100000);v157_write(V157_ADBE+0x4090,0x80);v157_write(V157_ADBE+0x2040,0xffff0202);
    v157_or(V157_ADBE+0x1038,0x100);v157_or(V157_ADBE+0x1038,1);v157_or(V157_TG+4,0x80000000);
    int tg_rc=v157_poll(V157_TG+4,1,1,100,1000);
    v157_write(V157_DP+0x600,0);v157_write(V157_DP+0x3c,0x20);v157_write(V157_DP+0x604,0xf0);
    v157_write(V157_DP+0x44,0);v157_and(V157_DP+0x608,~3U);
    v157_write(V157_DP+0x18,0x9e);v157_write(V157_DP+0x24,0x10);
    v157_and(V157_DP+0x28,~0x80U);v157_and(V157_DP+0x2c,~8U);
    int pll_rc=v157_poll(V157_DP+0x6c0,0x10,0x10,50,1000);
    v157_and(V157_DP+0x60c,~4U);v157_write(V157_DP+0x70c,0);v157_write(V157_DP+0x710,0x80);
    v157_write(V157_DP+0x714,0);v157_and(V157_DP+0x20,~0x40U);v157_write(V157_DP+0x800,0x109);
    v157_write(V157_DP+0x1d0,0x12);v157_write(V157_DP+0x1d4,8);v157_write(V157_DP+0x1d8,8);
    v157_write(V157_DP+0x1e0,0x40);v157_or(V157_DP+0x640,0x44);v157_or(V157_DP+0x20,0x80);
    msleep(100);
    *frame1=v157_read(V157_ADBE+0x1034);*tg=v157_read(V157_TG+4);*dpclk=v157_read(V157_DP+0x604);
    *vtotal=((v157_read(V157_DP+0x94)&0xffU)<<8)|(v157_read(V157_DP+0x90)&0xffU);
    *htotal=((v157_read(V157_DP+0xb0)&0xffU)<<8)|(v157_read(V157_DP+0xac)&0xffU);
    wputs(fd,"V157_STAGE5_VIDEO rc=");wput_int(fd,tg_rc?tg_rc:pll_rc?pll_rc:v157_error);
    wputs(fd," tg_rc=");wput_int(fd,tg_rc);
    wputs(fd," pll_rc=");wput_int(fd,pll_rc);
    wputs(fd," frame0=");wput_hex64(fd,*frame0,8);wputs(fd," frame1=");wput_hex64(fd,*frame1,8);
    wputs(fd," tg=");wput_hex64(fd,*tg,8);wputs(fd," dp604=");wput_hex64(fd,*dpclk,8);
    for(uint64_t o=0x90;o<=0xcc;o+=4){wputs(fd," m");wput_hex64(fd,o,3);wputs(fd,"=");wput_hex64(fd,v157_read(V157_DP+o),8);}
    wputs(fd,"\r\n");return tg_rc?tg_rc:pll_rc?pll_rc:v157_error;
}
static long v157_read_sysint(const char *path)
{
    long f=sc4(SYS_openat,AT_FDCWD,(long)path,O_RDONLY,0);
    if(f<0)return f;
    char b[32];long n=sc3(SYS_read,f,(long)b,sizeof(b)-1);
    sc1(SYS_close,f);if(n<=0)return n?n:-61;
    long value=0;unsigned i=0;
    while(i<(unsigned)n && b[i]>='0' && b[i]<='9'){value=value*10+b[i]-'0';i++;}
    return i?value:-22;
}
#define V157_SYS_IOCTL 29
#define V157_SYS_MKNODAT 33
#define V157_I2C_RDWR 0x0707
#define V157_I2C_M_RD 1
struct v157_i2c_msg { uint16_t addr, flags, len; uint8_t *buf; };
struct v157_i2c_rdwr { struct v157_i2c_msg *msgs; uint32_t nmsgs; };
static long v157_sys_write(const char *path,const char *val)
{
    long f=sc4(SYS_openat,AT_FDCWD,(long)path,O_WRONLY,0);
    if(f<0)return f;
    long n=sc3(SYS_write,f,(long)val,(long)slen(val));sc1(SYS_close,f);
    return n==(long)slen(val)?0:n<0?n:-5;
}
static int v157_backlight_dir(char *out,size_t cap)
{
    long d=sc4(SYS_openat,AT_FDCWD,(long)"/sys/class/backlight",O_RDONLY|O_DIRECTORY,0);
    if(d<0)return (int)d;
    char buf[1024];int rc=-2;
    for(;;){
        long n=sc3(SYS_getdents64,d,(long)buf,sizeof(buf));
        if(n<=0){if(n<0)rc=(int)n;break;}
        for(long p=0;p<n;){
            struct linux_dirent64 *e=(struct linux_dirent64 *)(buf+p);
            if(e->d_reclen<offsetof(struct linux_dirent64,d_name)+2 || p+e->d_reclen>n){rc=-22;goto done;}
            if(e->d_name[0]!='.'){
                scopy(out,"/sys/class/backlight/",cap);sappend(out,e->d_name,cap);
                rc=0;goto done;
            }
            p+=e->d_reclen;
        }
    }
done:sc1(SYS_close,d);return rc;
}
static void v157_bl_path(char *out,size_t cap,const char *dir,const char *name)
{
    scopy(out,dir,cap);sappend(out,"/",cap);sappend(out,name,cap);
}
static int v157_i2c_read6(int fd,uint8_t out[6])
{
    uint8_t reg[2]={0x06,0x00};
    struct v157_i2c_msg msg[2]={{0x3c,0,2,reg},{0x3c,V157_I2C_M_RD,6,out}};
    struct v157_i2c_rdwr req={msg,2};
    long rc=sc3(V157_SYS_IOCTL,fd,V157_I2C_RDWR,(long)&req);
    return rc==2?0:rc<0?(int)rc:-5;
}
static int v157_i2c_write1(int fd,uint8_t reg,uint8_t val)
{
    uint8_t data[3]={0x06,reg,val};
    struct v157_i2c_msg msg={0x3c,0,3,data};
    struct v157_i2c_rdwr req={&msg,1};
    long rc=sc3(V157_SYS_IOCTL,fd,V157_I2C_RDWR,(long)&req);
    return rc==1?0:rc<0?(int)rc:-5;
}
static int v157_wifi_pmu_before=-1, v157_wifi_pmu_after=-1;
static int v157_wifi_pmu_reset(int fd)
{
    (void)fd;
    uint8_t reg[2]={0x04,0x03}, value=0;
    struct v157_i2c_msg read_msg[2]={{0x3c,0,2,reg},{0x3c,V157_I2C_M_RD,1,&value}};
    struct v157_i2c_rdwr read_req={read_msg,2};
    long bus=sc4(SYS_openat,AT_FDCWD,(long)"/dev/i2c-0",O_RDWR,0);
    if(bus<0)return (int)bus;
    long rc=sc3(V157_SYS_IOCTL,bus,V157_I2C_RDWR,(long)&read_req);
    if(rc!=2){sc1(SYS_close,bus);return rc<0?(int)rc:-5;}
    v157_wifi_pmu_before=value;
    if(value!=0x0b && value!=0x09){sc1(SYS_close,bus);return -22;}
    if(value==0x0b){
        uint8_t data[3]={0x04,0x03,0x09};
        struct v157_i2c_msg write_msg={0x3c,0,3,data};
        struct v157_i2c_rdwr write_req={&write_msg,1};
        rc=sc3(V157_SYS_IOCTL,bus,V157_I2C_RDWR,(long)&write_req);
        if(rc!=1){sc1(SYS_close,bus);return rc<0?(int)rc:-5;}
        msleep(50);
        value=0;
        rc=sc3(V157_SYS_IOCTL,bus,V157_I2C_RDWR,(long)&read_req);
        if(rc!=2){sc1(SYS_close,bus);return rc<0?(int)rc:-5;}
    }
    sc1(SYS_close,bus);
    v157_wifi_pmu_after=value;
    return value==0x09?0:-5;
}
static int v157_stage6_backlight(int fd)
{
    char dir[160]={0},path[192],buspath[64];
    uint8_t pre_pmic[6]={0},post_pmic[6]={0};
    long pre_bl=-1,actual=-1,power=-1,mod_rc=-1,bp=-1,sys=-1;
    int bus=-1,rd=-1,verified=0,wr=-1,dwi=-1,rc=0;
    int found=-2;
    for(int retry=0;retry<10;retry++){
        found=v157_backlight_dir(dir,sizeof(dir));
        if(!found)break;
        msleep(100);
    }
    if(found){rc=found;goto report;}
    v157_bl_path(path,sizeof(path),dir,"actual_brightness");pre_bl=v157_read_sysint(path);
    if(pre_bl<0){rc=(int)pre_bl;goto report;}
    long k=sc4(SYS_openat,AT_FDCWD,(long)"/lib/modules/i2c-dev.ko",O_RDONLY,0);
    if(k<0){mod_rc=k;rc=(int)k;goto report;}
    mod_rc=sc3(SYS_finit_module,k,(long)"",0);sc1(SYS_close,k);
    if(mod_rc<0&&mod_rc!=-17){rc=(int)mod_rc;goto report;}
    msleep(50);
    for(int n=0;n<=7;n++){
        scopy(buspath,"/sys/bus/i2c/devices/",sizeof(buspath));
        char suffix[7]={(char)('0'+n),'-','0','0','3','c',0};sappend(buspath,suffix,sizeof(buspath));
        long d=sc4(SYS_openat,AT_FDCWD,(long)buspath,O_RDONLY|O_DIRECTORY,0);
        if(d>=0){sc1(SYS_close,d);bus=n;break;}
    }
    if(bus<0){rc=-2;goto report;}
    scopy(buspath,"/dev/i2c-",sizeof(buspath));
    char digit[2]={(char)('0'+bus),0};sappend(buspath,digit,sizeof(buspath));
    long f=sc4(SYS_openat,AT_FDCWD,(long)buspath,O_RDWR,0);
    if(f==-2){
        long mk=sc4(V157_SYS_MKNODAT,AT_FDCWD,(long)buspath,0020000|0600,(89<<8)|bus);
        if(mk<0&&mk!=-17){rc=(int)mk;goto report;}
        f=sc4(SYS_openat,AT_FDCWD,(long)buspath,O_RDWR,0);
    }
    if(f<0){rc=(int)f;goto report;}
    rd=v157_i2c_read6((int)f,pre_pmic);
    if(rd<0){rc=rd;goto close_i2c;}
    verified=pre_bl>=0&&(((unsigned)pre_pmic[0]<<3)|(pre_pmic[1]&7U))==(unsigned)pre_bl;
    if(!verified){rc=-22;goto close_i2c;}
    v157_bl_path(path,sizeof(path),dir,"bl_power");bp=v157_sys_write(path,"0\n");
    if(bp<0){rc=(int)bp;goto close_i2c;}
    v157_bl_path(path,sizeof(path),dir,"brightness");sys=v157_sys_write(path,"1500\n");
    if(sys<0){rc=(int)sys;goto close_i2c;}
    wr=v157_i2c_write1((int)f,0x04,0x3f);
    if(!wr)wr=v157_i2c_write1((int)f,0x05,0x05);
    if(wr<0){rc=wr;goto close_i2c;}
    v157_write(0x20e200014ULL,0xa0000000U|1500U);
    v157_write(0x20e200010ULL,0x71);
    dwi=v157_poll(0x20e200010ULL,1,0,50,100);
    if(dwi<0&&!rc)rc=dwi;
    {int post_rd=v157_i2c_read6((int)f,post_pmic);if(post_rd<0&&!rc)rc=post_rd;}
close_i2c:
    sc1(SYS_close,f);
    if(verified){
        v157_bl_path(path,sizeof(path),dir,"actual_brightness");actual=v157_read_sysint(path);
        v157_bl_path(path,sizeof(path),dir,"bl_power");power=v157_read_sysint(path);
    }
report:
    wputs(fd,"V157_STAGE6_BACKLIGHT bl_dir=");wputs(fd,dir[0]?dir:"none");
    wputs(fd," pre_bl=");wput_int(fd,pre_bl);wputs(fd," i2c_mod_rc=");wput_int(fd,mod_rc);
    wputs(fd," i2c_bus=");wput_int(fd,bus);wputs(fd," pmic_rd_rc=");wput_int(fd,rd);
    wputs(fd," pmic_verify=");wput_int(fd,verified);wputs(fd," pre_pmic=");v157_hexbytes(fd,pre_pmic,6);
    wputs(fd," pmic_wr_rc=");wput_int(fd,wr);wputs(fd," post_pmic=");v157_hexbytes(fd,post_pmic,6);
    wputs(fd," bl_power_rc=");wput_int(fd,bp);wputs(fd," sys_rc=");wput_int(fd,sys);
    wputs(fd," dwi_rc=");wput_int(fd,dwi);wputs(fd," actual_brightness=");wput_int(fd,actual);
    wputs(fd," bl_power=");wput_int(fd,power);wputs(fd," rc=");wput_int(fd,rc?rc:v157_error);
    wputs(fd,"\r\n");
    if(!rc && !v157_error){
        long t=sc4(SYS_openat,AT_FDCWD,(long)"/dev/tty0",O_WRONLY|O_NONBLOCK,0);
        if(t>=0){
            wputs((int)t,"\r\n[V157 EARLY BOOT] 1536x2048 XRGB8888 eDP + D2089 WLED ACTIVE\r\n"
                "[V157 EARLY BOOT] Live kernel fbcon boot log preserved above.\r\n");
            sc1(SYS_close,t);
        }
    }
    return rc?rc:v157_error;
}
static int v157_disp_pattern(int fd)
{
    long t=sc4(SYS_openat,AT_FDCWD,(long)"/dev/tty0",O_WRONLY|O_NONBLOCK,0);
    if(t<0){wputs(fd,"V157_DISP_PATTERN_DONE rc=");wput_int(fd,t);wputs(fd,"\r\n");return (int)t;}
    wputs((int)t,"\033[2J\033[H\033[1;37m"
        "\033[16;4HV144 J72 LINUX DISPLAY"
        "\033[17;4H1536x2048 XRGB8888 eDP"
        "\033[18;4HDP timing VFP7 HFP14 VBP3 HBP54"
        "\033[19;4HADBE0 LUT + CSC + D2089 WLED"
        "\033[20;4HRGBW TOP / CMYW BOTTOM"
        "\033[22;4HLinux: ");
    long vf=sc4(SYS_openat,AT_FDCWD,(long)"/proc/version",O_RDONLY,0);
    if(vf>=0){char b[52];long n=sc3(SYS_read,vf,(long)b,sizeof(b));sc1(SYS_close,vf);
        if(n>0){long i=0;while(i<n&&b[i]!='\n')i++;write_all((int)t,b,(size_t)i);}}
    wputs((int)t,"\033[24;4HTG=");wput_hex64((int)t,v157_read(V157_TG+4),8);
    wputs((int)t," DP_H=");wput_hex64((int)t,v157_read(V157_DP+0xac),2);
    wputs((int)t,"\033[0m\r\n");sc1(SYS_close,t);
    long m=sc4(SYS_openat,AT_FDCWD,(long)"/dev/mem",O_RDWR|O_SYNC,0);
    if(m<0){wputs(fd,"V157_DISP_PATTERN_DONE rc=");wput_int(fd,m);wputs(fd,"\r\n");return (int)m;}
    const long fbsize=256L*1536L*4L;
    const uint32_t top[]={0x00ff0000U,0x0000ff00U,0x000000ffU,0x00ffffffU};
    const uint32_t bot[]={0x0000ffffU,0x00ff00ffU,0x00ffff00U,0x00ffffffU};
    long count[2]={0,0};int rc=0;
    for(unsigned half=0;half<2;half++){
        long off=V157_FB+(half?1792L*1536L*4L:0L);
        long map=sc6(SYS_mmap,0,fbsize,PROT_READ|PROT_WRITE,MAP_SHARED,m,off);
        if(map<0&&map>-4096){rc=(int)map;break;}
        volatile uint32_t *px=(volatile uint32_t *)map;
        const uint32_t *colors=half?bot:top;
        for(unsigned y=0;y<256;y++)for(unsigned x=0;x<1536;x++){
            uint32_t c=colors[x/384];px[y*1536+x]=c;if(c)count[half]++;
        }
        __asm__ volatile("dsb sy" ::: "memory");sc2(SYS_munmap,map,fbsize);
    }
    sc1(SYS_close,m);
    wputs(fd,"V157_DISP_PATTERN_DONE rc=");wput_int(fd,rc);
    wputs(fd," top_nz=");wput_int(fd,count[0]);wputs(fd," bot_nz=");wput_int(fd,count[1]);wputs(fd,"\r\n");
    return rc;
}
static int v157_disp_bringup(int fd)
{
    v157_error=0;v157_last_int_sta=0;v157_last_aux_sta=0;int lock=0,hpd=0,aux_ok=0,trained=0,rc;
    uint32_t f0=0,f1=0,tg=0,dpclk=0,vt=0,ht=0;
    wputs(fd,"V157_DISP_BRINGUP_BEGIN\r\n");
    rc=v157_stage1(fd);if(rc)goto out;
    rc=v157_stage2(fd);if(rc)goto out;
    rc=v157_stage3(fd,&lock,&hpd,&aux_ok);if(rc)goto out;
    rc=v157_stage4(fd,&trained);if(rc)goto out;
    rc=v157_stage5(fd,&f0,&f1,&tg,&dpclk,&vt,&ht);if(rc)goto out;
    rc=v157_stage6_backlight(fd);
out:
    msleep(500);
    wputs(fd,"V157_DISP_BRINGUP_DONE rc=");wput_int(fd,rc);
    wputs(fd," pll_lock=");wput_int(fd,lock);wputs(fd," hpd=");wput_int(fd,hpd);
    wputs(fd," aux_ok=");wput_int(fd,aux_ok);wputs(fd," trained=");wput_int(fd,trained);
    wputs(fd," tg_active=");wput_int(fd,(tg&1)!=0);wputs(fd," frame0=");wput_hex64(fd,f0,8);
    wputs(fd," frame1=");wput_hex64(fd,f1,8);wputs(fd," dp_vtotal=");wput_hex64(fd,vt,8);
    wputs(fd," dp_htotal=");wput_hex64(fd,ht,8);wputs(fd," bl=");wput_int(fd,rc?0:1500);wputs(fd,"\r\n");
    return rc;
}
