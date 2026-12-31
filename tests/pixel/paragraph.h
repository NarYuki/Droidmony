// Exercise shaping and fallback separately from the glyph-atlas test.
// The caller defines LOAD and supplies raster and native GPU canvases.
// Each input is synthetic and can be investigated by its row number.
static int paragraphs(void *lib, Handle raster, Handle gpu, ImageInfo info, int reps, int fs) {
    static const struct Sample { const char *a, *b; int rtl; } samples[] = {
        {"系统和更新　", "版本 7.0.0.107（测试）", 0},
        {"字体大小与粗细", "　←　取消　确定　→", 0},
        {"显示和亮度　", "1344 × 2992　120 Hz", 0},
        {"連線　", "設定　日本語の表示　カタカナ", 0},
        {"한국어", "　화면 밝기 설정", 0},
        {"office • ﬁle　", "Cafe\u0301 / Café　A\u030a vs Å", 0},
        {"Setări · Ελληνικά", "　Настройки", 0},
        {"١٢٣", " إعدادات الشاشة 120 Hz", 1},
        {"מסך", " · בהירות 42%", 1},
        {"प्रदर्शन", " और चमक", 0},
        {"ตั้งค่า", " หน้าจอและความสว่าง", 0},
        {"⅓ + ⅔ = 1　", "± − ÷ × ≈ ≠ ≤ ≥ ㏑", 0},
        {"组合表情　", "✈️  👍🏽  👩‍💻  🏳️‍🌈  1️⃣  🇨🇳", 0},
        {"天气　", "☀︎　☀️　🌧️　🌙　26 °C", 0},
        {"折行测试　", "滑动页面时，小号文字和标点也要完整显示，混排 Latin 0123456789 与中文，检查换行、字距和字重。", 0},
    };
    LOAD(int,ErrorCodeGet,void)
    LOAD(Handle,CreateSharedFontCollection,void)
    LOAD(void,DestroyFontCollection,Handle)
    LOAD(Handle,CreateTypographyStyle,void)
    LOAD(void,DestroyTypographyStyle,Handle)
    LOAD(void,SetTypographyTextDirection,Handle,int)
    LOAD(Handle,CreateTextStyle,void)
    LOAD(void,DestroyTextStyle,Handle)
    LOAD(void,SetTextStyleColor,Handle,uint32_t)
    LOAD(void,SetTextStyleFontWeight,Handle,int)
    LOAD(void,SetTextStyleFontSize,Handle,double)
    LOAD(Handle,CreateTypographyHandler,Handle,Handle)
    LOAD(void,DestroyTypographyHandler,Handle)
    LOAD(void,TypographyHandlerPushTextStyle,Handle,Handle)
    LOAD(void,TypographyHandlerAddText,Handle,const char *)
    LOAD(void,TypographyHandlerPopTextStyle,Handle)
    LOAD(Handle,CreateTypography,Handle)
    LOAD(void,DestroyTypography,Handle)
    LOAD(void,TypographyLayout,Handle,double)
    LOAD(double,TypographyGetHeight,Handle)
    LOAD(double,TypographyGetLongestLine,Handle)
    LOAD(size_t,TypographyGetLineCount,Handle)
    LOAD(int32_t,TypographyGetUnresolvedGlyphsCount,Handle)
    LOAD(void,TypographyPaint,Handle,Handle,double,double)
    LOAD(void,CanvasClear,Handle,uint32_t)
    LOAD(bool,CanvasReadPixels,Handle,ImageInfo*,void*,uint32_t,int32_t,int32_t)
    enum { count=sizeof(samples)/sizeof(*samples) };
    const int w=info.width,h=info.height;
    const size_t bytes=(size_t)w*h*4;
    if (fs>110 || w<640 || h<1200) return 2;
    Handle fc=CreateSharedFontCollection();
    uint32_t *ref=malloc(bytes), *first=malloc(bytes), *px=malloc(bytes);
    if (!fc || !ref || !first || !px) return 30;
    unsigned missing=0, fail=0, empty=0, frames=0, changed=0, lines=0;
    uint64_t absent=0, extra=0;
    for (int theme=0;theme<2;theme++) {
        int row=0;
        uint32_t bg=theme?0xff121212:0xffffffff;
        while (row<count) {
            Handle objects[count];
            int begin=row, top[count+1], y=16;
            for (;row<count;row++) {
                const struct Sample s=samples[row];
                Handle style=CreateTypographyStyle();
                if (!style) return 31;
                SetTypographyTextDirection(style,s.rtl?0:1);
                Handle build=CreateTypographyHandler(style,fc);
                if (!build) return 32;
                for (int i=0;i<2;i++) {
                    Handle txt=CreateTextStyle();
                    if (!txt) return 33;
                    SetTextStyleColor(txt,theme?(i?0xffededed:0xff8fbaff):(i?0xff151515:0xff133f9f));
                    SetTextStyleFontSize(txt,fs);
                    SetTextStyleFontWeight(txt,i?3:6); // regular and bold
                    TypographyHandlerPushTextStyle(build,txt);
                    TypographyHandlerAddText(build,i?s.b:s.a);
                    TypographyHandlerPopTextStyle(build);
                    DestroyTextStyle(txt);
                }
                Handle para=CreateTypography(build);
                DestroyTypographyHandler(build);
                DestroyTypographyStyle(style);
                if (!para) return 34;
                // Reserve two em at the right edge for trailing spaces, glyph
                // overhang and line breaking in the largest test sizes.
                int width=w-48-2*fs;
                if (row==count-1 && width>w*3/4) width=w*3/4;
                TypographyLayout(para,width);
                double hh=TypographyGetHeight(para), ww=TypographyGetLongestLine(para);
                size_t length=TypographyGetLineCount(para);
                int gaps=TypographyGetUnresolvedGlyphsCount(para);
                if (!(hh>0 && hh<=h && ww>0 && ww<=w-32 && length>0 && length<=64) ||
                    (row==count-1 && fs>=36 && length<2)) {
                    printf("layout row=%d height=%.2f width=%.2f lines=%zu\n",row,hh,ww,length);
                    return 35;
                }
                int end=y+(int)hh+16;
                if (end>=h) {
                    DestroyTypography(para);
                    if (row==begin) return 36;
                    break;
                }
                if (gaps) {
                    printf("unresolved row=%d count=%d\n",row,gaps);
                    missing+=(unsigned)(gaps>0?gaps:1);
                }
                lines+=(unsigned)length;
                objects[row]=para;
                top[row]=y;
                y=end;
            }
            top[row]=y;
            for (int frame=-1;frame<reps;frame++) {
                Handle target=frame<0?raster:gpu;
                uint32_t *dest=frame<0?ref:(frame==0?first:px);
                CanvasClear(target,bg);
                for (int j=begin;j<row;j++) TypographyPaint(objects[j],target,18.25,top[j]+0.5);
                if (!CanvasReadPixels(target,&info,dest,4*w,0,0)) return 37;
                if (frame<0) continue;
                frames++;
                if (frame) {
                    changed+=memcmp(first,px,bytes)!=0;
                    continue;
                }
                // A match with both canvases clipped would be meaningless.
                for (int z=0;z<h;z++) {
                    int x=z*w;
                    if (different(ref[x],bg) || different(first[x],bg) ||
                        different(ref[x+w-1],bg) || different(first[x+w-1],bg)) {
                        printf("ink reaches the edge, row group %d..%d\n",begin,row-1);
                        return 39;
                    }
                }
                for (int j=begin;j<row;j++) {
                    unsigned a=0,b=0;
                    for (int k=w*top[j];k<w*top[j+1];k++) {
                        a+=different(ref[k],bg);
                        b+=different(first[k],bg);
                    }
                    if (a<25 || b<25) empty++;
                    if (a*98>b*100 || b*98>a*100) {
                        printf("coverage row=%d raster=%u gpu=%u\n",j,a,b);
                        fail++;
                    }
                }
                absent+=unsupported(ref,first,w,h,bg);
                extra+=unsupported(first,ref,w,h,bg);
            }
            for (int j=begin;j<row;j++) DestroyTypography(objects[j]);
        }
    }
    DestroyFontCollection(fc);
    free(px); free(first); free(ref);
    int error=ErrorCodeGet();
    printf("paragraphs %dx%d font=%d themes=2 cases=%d lines=%u frames=%u unresolved=%u "
           "blank=%u coverage=%u absent=%llu extra=%llu changed=%u error=%d\n",w,h,fs,count,lines,
           frames,missing,empty,fail,(unsigned long long)absent,(unsigned long long)extra,changed,error);
    return (error||missing||empty||fail||absent||extra||changed)?38:0;
}
