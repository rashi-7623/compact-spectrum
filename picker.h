// Gradient editor owns a temporary draft; never write settings while editing.
static int picking;
static struct {
    int meter, index, drag, typing, selectAll, fixedEmber, originalLight;
    int stopPressX,stopPressY,stopOrigin,stopMoving;
    CsgDraft stopBefore;
    CsgLegacyKey originalKey, originalGlobal;
    double hue, saturation, value;
    char hex[7], percent[12];
    const char *hint;
} picker;
static const COLORREF swatches[] = {RGB(255, 76, 109), RGB(255, 144, 62), RGB(255, 218, 68),
    RGB(182, 249, 74), RGB(20, 231, 136), RGB(40, 228, 234), RGB(63, 139, 255),
    RGB(145, 90, 255), RGB(238, 85, 217), RGB(255, 255, 255), RGB(28, 29, 36)};
static COLORREF pickerSelectedColor(void) { return gradientDraft.value.stop[picker.index].color; }
static int pickerPosition(int i) {
    int p = gradientDraft.value.stop[i].pos;
    return gradientDraft.reverse ? 1000 - p : p;
}
static int pickerInterior(void) { return picker.index > 0 && picker.index < gradientDraft.value.count - 1; }
static void pickerUpdateHex(void) {
    COLORREF c = pickerSelectedColor();
    sprintf(picker.hex, "%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
}
static void pickerUpdatePosition(void) { snprintf(picker.percent, sizeof picker.percent, "%.1f", pickerPosition(picker.index)/10.); }
static void pickerSelect(int index) {
    picker.index = clamp(index, 0, gradientDraft.value.count - 1);
    picker.typing = 0;
    toHsv(pickerSelectedColor(), &picker.hue, &picker.saturation, &picker.value);
    pickerUpdateHex(); pickerUpdatePosition();
    InvalidateRect(panel, NULL, FALSE);
}
static void pickerMark(void) {
    gradientPreviewChanged();
    picker.hint = NULL;
    repaint = 1;
    InvalidateRect(panel, NULL, FALSE);
}
static void pickerBegin(int meter, int index) {
    picking = 1;
    picker.meter = meter;
    pickerScroll = 0;
    entrance = (Motion){0, 1, clockMs(), &entrance};
    picker.drag = picker.typing = picker.stopMoving = 0;
    picker.hint = gradientOpaque ? "Stored gradient unavailable; Apply blocked." : NULL;
    picker.fixedEmber = meter == SPECTROGRAM && !style.heatMap && work.paint[meter].palette == SHARED;
    picker.originalKey = gradientLiveKey(meter);
    picker.originalGlobal = gradientLiveKey(CSG_GLOBAL);
    picker.originalLight = opt.light;
    CsgGradient g; int reverse;
    gradientImport(meter, picker.fixedEmber, &g, &reverse);
    gradientPreviewClose();
    csg_draft_begin(&gradientDraft, &g, reverse);
    gradientTarget = meter; gradientFixedEmber = picker.fixedEmber;
    int target = clamp(index, 0, 2)*500, best = 0;
    if (meter == CSG_GLOBAL && reverse) target = 1000 - target;
    for (int i = 1; i < g.count; i++)
        if (abs(g.stop[i].pos-target) < abs(g.stop[best].pos-target)) best = i;
    pickerSelect(best);
}
static void pickerOpen(int index) { pickerBegin(CSG_GLOBAL, index); }
static void pickerRelease(void) {
    picker.drag = picker.stopMoving = 0;
    if (GetCapture() == panel) ReleaseCapture();
}
static void pickerCancelDrag(void) {
    if(picker.drag==3&&picker.stopMoving){
        gradientDraft=picker.stopBefore;
        pickerSelect(picker.index);
        pickerMark();
    }
    pickerRelease();
}
static int pickerDragThreshold(int x,int y) {
    UINT dots=panel?GetDpiForWindow(panel):96;
    if(!dots)dots=96;
    int dx=max(1,GetSystemMetricsForDpi(SM_CXDRAG,dots));
    int dy=max(1,GetSystemMetricsForDpi(SM_CYDRAG,dots));
    return fabs((x-picker.stopPressX)*panelScale)>=dx||
           fabs((y-picker.stopPressY)*panelScale)>=dy;
}
static COLORREF pickerRampColor(double t) {
    static uint32_t lut[CSG_LUT];
    static unsigned revision;
    if (revision != gradientSerial) {
        csg_bake(&gradientDraft.value, vivid, lut);
        revision = gradientSerial;
    }
    return lut[rampIndex(t, gradientDraft.reverse)];
}
static COLORREF rampFrame(void) { return opt.light ? RGB(142,149,160) : RGB(96,104,116); }
static int pickerSetColor(COLORREF c) {
    if (!csg_color(&gradientDraft, picker.index, c)) return 0;
    pickerMark();
    toHsv(c, &picker.hue, &picker.saturation, &picker.value);
    pickerUpdateHex();
    return 1;
}
static int pickerApplyInput(void) {
    if (!picker.typing) return 1;
    if (picker.typing == 1) {
        if (strlen(picker.hex) != 6) { picker.hint = "Enter six hex digits."; InvalidateRect(panel, NULL, FALSE); return 0; }
        char *end; unsigned rgb = strtoul(picker.hex, &end, 16);
        if (*end || !pickerSetColor(RGB(rgb >> 16, rgb >> 8, rgb))) return 0;
    } else {
        char *end;
        double value = strtod(picker.percent, &end);
        int position;
        if (end == picker.percent || *end || !csg_percent(value, &position) ||
            !csg_move(&gradientDraft, picker.index, position)) {
            picker.hint = "Position must be between neighboring stops.";
            InvalidateRect(panel, NULL, FALSE);
            return 0;
        }
        pickerMark(); pickerUpdatePosition();
    }
    picker.typing = 0;
    return 1;
}
static void pickerClose(int apply) {
    int delta = csg_delta(&gradientDraft);
    if (apply && !pickerApplyInput()) return;
    delta = csg_delta(&gradientDraft);
    if (apply && delta > 0) {
        if (gradientOpaque) {
            picker.hint = "Unsupported stored gradient; existing data kept.";
            InvalidateRect(panel, NULL, FALSE);
            return;
        }
        CsgGradient current; int reverse;
        CsgLegacyKey key = gradientLiveKey(picker.meter), global = gradientLiveKey(CSG_GLOBAL);
        int fixed = picker.meter == SPECTROGRAM && !style.heatMap && work.paint[picker.meter].palette == SHARED;
        gradientImport(picker.meter, fixed, &current, &reverse);
        if (!csg_key_equal(&key, &picker.originalKey) || fixed != picker.fixedEmber ||
            (picker.meter < MODE_COUNT && work.paint[picker.meter].palette == SHARED &&
             !csg_key_equal(&global, &picker.originalGlobal)) ||
            csg_commit(&gradientDraft, &current, &reverse) < 0) {
            picker.hint = "Color changed elsewhere. Cancel and reopen.";
            InvalidateRect(panel, NULL, FALSE);
            return;
        }
        if (picker.meter == CSG_GLOBAL) {
            // Legacy global projection is *display-oriented*; the optional
            // canonical stops and base reverse supply the exact new ramp.
            opt.start = csg_sample_unchecked(&current, reverse ? 1 : 0, vivid);
            opt.end = csg_sample_unchecked(&current, reverse ? 0 : 1, vivid);
            if (current.kind == CSG_LEGACY_HSV && !reverse && current.count == 2)
                style.useMid = 0; // keep the unused legacy middle value
            else {
                style.mid = csg_sample_unchecked(&current, .5, vivid);
                style.useMid = 1;
            }
            mapPalette(CUSTOM - 1);
            gradientStoreStops(CSG_GLOBAL, &current, reverse);
        } else {
            int meter = picker.meter;
            if (!gradientStored(meter)) gradientClear(meter);
            Paint *p = &work.paint[meter];
            if (delta & CSG_CHANGED_STOPS) {
                *p = (Paint){CUSTOM, reverse, {csg_sample_unchecked(&current,0,vivid),
                    csg_sample_unchecked(&current,.5,vivid), csg_sample_unchecked(&current,1,vivid)}};
                gradientStoreStops(meter, &current, 0);
            } else {
                if (picker.fixedEmber) p->palette = EMBER;
                p->reverse = reverse ^ (p->palette == SHARED ? gradientGlobalReverse() : 0);
                gradientBind(meter, 0);
            }
            if (meter == SPECTROGRAM) style.heatMap = 1;
        }
        resetGraph = 1;
    }
    pickerRelease();
    picking = 0;
    gradientPreviewClose();
    slideDirection = -1;
    entrance = (Motion){0, 1, clockMs(), &entrance};
    repaint = 1;
    if (apply && delta > 0) refresh();
    else InvalidateRect(panel, NULL, FALSE);
}
static void pickerDot(int x, int y, int radius, COLORREF c) {
    pill(pt(x - radius), pt(y - radius), pt(radius * 2), pt(radius * 2), c);
}

// One bitmap transfer per field. Reuse the saturation/value plane while only
// the marker moves. A Windows 32-bit DIB stores BGR bytes, unlike COLORREF.
enum PickerField { PALETTE_RAMP, SV_PLANE, HUE_RAMP };
static void pickerField(int y, int height, enum PickerField field) {
    enum { W = 450, H = 130 };
    int plane = field == SV_PLANE;
    static DWORD pixels[H][W];
    static double previousHue = -1;
    DWORD line[W];
    BITMAPINFO info = {0};
    info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), W, plane ? -H : -1, 1, 32, BI_RGB};
    if (!plane || picker.hue != previousHue) {
        for (int x = 0; x < W; x++) {
            double t = (double)x / (W - 1);
            COLORREF c = field == PALETTE_RAMP
                             ? pickerRampColor(t)
                         : plane ? hsv(picker.hue, t, 1)
                                 : hsv(t * 360, 1, 1);
            if (plane) {
                for (int j = 0; j < H; j++) {
                    int f = H - 1 - j;
                    pixels[j][x] = RGB(GetBValue(c) * f / (H - 1), GetGValue(c) * f / (H - 1),
                                       GetRValue(c) * f / (H - 1));
                }
            } else
                line[x] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
        }
        if (plane) previousHue = picker.hue;
    }
    if (field == PALETTE_RAMP) pill(pt(17), pt(y - 1), pt(452), pt(height + 2), rampFrame());
    int radius = pt(min(24, height));
    HRGN mask = CreateRoundRectRgn(pt(18), pt(y), pt(468) + 1, pt(y + height) + 1, radius, radius);
    int saved = SaveDC(dc);
    if (saved && mask) {
        POINT origin;
        GetViewportOrgEx(dc, &origin);
        OffsetRgn(mask, origin.x, origin.y);
        ExtSelectClipRgn(dc, mask, RGN_AND);
    }
    int stretch = SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, pt(18), pt(y), pt(450), pt(height), 0, 0, W, plane ? H : 1,
                  plane ? &pixels[0][0] : line, &info, DIB_RGB_COLORS, SRCCOPY);
    if (saved) RestoreDC(dc, saved);
    else if (stretch) SetStretchBltMode(dc, stretch);
    DeleteObject(mask);
}

static void pickerMarker(int x, int y, COLORREF c) {
    pickerDot(x, y, 10, RGB(25, 27, 33));
    pickerDot(x, y, 9, RGB(255, 255, 255));
    pickerDot(x, y, 6, c);
}

static int pickerX(int i) { return 18 + (int)round(449.*pickerPosition(i)/1000.); }
static void pickerButton(int x,int y,int w,const char *name,int active,int enabled) {
    if(enabled) {segment(x,y,w,name,active);return;}
    int left=pt(x),width=pt(x+w-4)-left,top=pt(y),height=pt(y+30)-top;
    pill(left,top,width,height,opt.light?RGB(240,240,240):RGB(32,32,32));
    centeredText(left+width/2,top+height/2,textFont,DIM,name,TA_CENTER);
}
static void paintPicker(void) {
    COLORREF selected = pickerSelectedColor();
    COLORREF surfaceColor = opt.light ? RGB(231,235,242) : RGB(38,40,49);
    box(0, 0, pt(486), pt(505), BG);
    label(pt(20), pt(17), textFont, WHITE, picker.meter == CSG_GLOBAL ? "Shared custom" : modes[picker.meter], 0);
    char text[80];
    snprintf(text,sizeof text,"%d / %d stops",gradientDraft.value.count,CSG_MAX);
    label(pt(174),pt(17),textFont,DIM,text,0);
    segment(350, 14, 118, "Reverse", gradientDraft.reverse);
    pickerField(54,18,PALETTE_RAMP);
    // Draw the selected marker last. Tab and Previous/Next also address
    // stops that are closer than the width of one pointer target.
    for(int pass=0;pass<2;pass++) for(int i=0;i<gradientDraft.value.count;i++) {
        if ((i == picker.index) != pass) continue;
        int x=pickerX(i), r=pass?9:6;
        box(pt(x),pt(72),max(1,pt(1)),pt(11),pass?WHITE:DIM);
        pickerDot(x,94,r+2,pass?WHITE:rampFrame());
        pickerDot(x,94,r,(COLORREF)gradientDraft.value.stop[i].color);
    }
    pickerButton(18,117,74,"Add +",0,gradientDraft.value.count<CSG_MAX);
    pickerButton(100,117,74,"Delete",0,pickerInterior());
    snprintf(text,sizeof text,"%s%s%%",pickerInterior()?"":"Fixed ",picker.percent);
    if(picker.typing==2) snprintf(text,sizeof text,"%s%s",picker.percent,picker.selectAll?"":"|");
    pickerButton(182,117,106,text,picker.typing==2,pickerInterior());
    segment(296,117,78,"Previous",0);
    segment(382,117,86,"Next",0);
    pickerField(158,130,SV_PLANE);
    pickerMarker(18+round(449*picker.saturation),158+round(129*(1-picker.value)),selected);
    pickerField(308,14,HUE_RAMP);
    pickerMarker(18+round(449*picker.hue/360),315,hsv(picker.hue,1,1));
    pickerDot(38,362,19,surfaceColor); pickerDot(38,362,17,selected);
    pill(pt(68),pt(344),pt(140),pt(36),picker.typing==1?GREEN:surfaceColor);
    if(picker.typing==1) pill(pt(70),pt(346),pt(136),pt(32),BG);
    snprintf(text,sizeof text,"#%s%s",picker.hex,picker.typing==1&&!picker.selectAll?"|":"");
    if(picker.typing==1&&picker.selectAll)
        pill(pt(87),pt(350),pt(102),pt(24),opt.light?RGB(192,239,221):RGB(24,67,51));
    centeredText(pt(138),pt(362),textFont,WHITE,text,TA_CENTER);
    snprintf(text,sizeof text,"H %d     S %d%%     V %d%%",(int)round(picker.hue),(int)round(picker.saturation*100),(int)round(picker.value*100));
    centeredText(pt(465),pt(362),textFont,DIM,text,TA_RIGHT);
    for(int i=0;i<(int)ARRAYSIZE(swatches);i++) {
        int x=33+i*42;pickerDot(x,410,16,selected==swatches[i]?WHITE:surfaceColor);
        pickerDot(x,410,14,BG);pickerDot(x,410,13,swatches[i]);
    }
    box(pt(18),pt(440),pt(450),1,surfaceColor);
    const char *hint=picker.hint?picker.hint:gradientOpaque?"Stored format unavailable; Apply blocked":
        picker.typing?"Enter: confirm field   Esc: cancel":picker.meter==CSG_GLOBAL?"Shared custom: previews all shared meters":
        picker.fixedEmber?"Apply uses Ember / Custom":gradientDraft.value.count==CSG_MAX?"Maximum 16 stops":
        "Tab: stop   R: reverse";
    // Keep errors and context readable above the two actions, even when long.
    label(pt(20),pt(444),textFont,DIM,hint,0);
    segment(250,467,105,"Cancel",0);
    pickerButton(363,467,108,"Apply",1,!gradientOpaque);
}
static void pickerAdd(int display) {
    unsigned selected;
    if (csg_add_sampled(&gradientDraft, display, vivid, &selected)) {
        pickerSelect(selected); pickerMark();
    } else {
        picker.hint = gradientDraft.value.count==CSG_MAX?"Maximum 16 stops.":"Choose a distinct interior position.";
        InvalidateRect(panel,NULL,FALSE);
    }
}
static void pickerAddGap(void) {
    int gap=0,pos=0;
    for(int i=1;i<gradientDraft.value.count;i++) {
        int a=gradientDraft.value.stop[i-1].pos,b=gradientDraft.value.stop[i].pos;
        if(b-a>gap){gap=b-a;pos=(a+b)/2;}
    }
    pickerAdd(gradientDraft.reverse?1000-pos:pos);
}
static void pickerDelete(void) {
    if(csg_remove(&gradientDraft,picker.index)) {
        pickerSelect(min(picker.index,gradientDraft.value.count-1));pickerMark();
    } else {picker.hint="Endpoints cannot be removed.";InvalidateRect(panel,NULL,FALSE);}
}
static void pickerStep(int step) {
    int screen=gradientDraft.reverse?gradientDraft.value.count-1-picker.index:picker.index;
    screen=(screen+step+gradientDraft.value.count)%gradientDraft.value.count;
    unsigned i;
    if(csg_index(&gradientDraft.value,screen,gradientDraft.reverse,&i))pickerSelect(i);
}
static void pickerFlip(void) {
    if(csg_flip(&gradientDraft)){pickerUpdatePosition();pickerMark();}
}
static void pickerMove(int x,int y) {
    if(!picker.drag)return;
    double t=clamp(x-18,0,449)/449.;
    if(picker.drag==3){
        if(!picker.stopMoving&&!pickerDragThreshold(x,y))return;
        picker.stopMoving=1;
        // Relative movement preserves the precise saved stop and the offset
        // inside its handle, including a round trip to the press coordinate.
        int position=picker.stopOrigin+(int)round((x-picker.stopPressX)*1000./449);
        if(csg_drag(&gradientDraft,picker.index,position)){pickerUpdatePosition();pickerMark();}
        return;
    }
    if(picker.drag==1){picker.saturation=t;picker.value=1-clamp(y-158,0,129)/129.;}
    else picker.hue=t*360;
    COLORREF c=hsv(picker.hue,picker.saturation,picker.value);
    if(csg_color(&gradientDraft,picker.index,c)){pickerUpdateHex();pickerMark();}
}
static void pickerClick(int x,int y) {
    if(y>=458&&y<=498&&x>=250&&x<472){
        if(x<=355)pickerClose(0);else if(x>=363)pickerClose(1);
        return;
    }
    if(!pickerApplyInput())return;
    if(x<12||x>=474)return;
    if(y>=14&&y<=44&&x>=350){pickerFlip();return;}
    if(y>=54&&y<=74&&x>=18&&x<=468){pickerAdd((int)round(clamp(x-18,0,449)*1000./449));return;}
    if(y>=79&&y<=110){
        int best=picker.index;
        for(int i=0;i<gradientDraft.value.count;i++)
            if(abs(pickerX(i)-x)<abs(pickerX(best)-x))best=i;
        if(abs(pickerX(best)-x)<=13){
            pickerSelect(best);
            if(pickerInterior()){
                picker.drag=3;picker.stopMoving=0;
                picker.stopPressX=x;picker.stopPressY=y;picker.stopOrigin=pickerPosition(best);
                picker.stopBefore=gradientDraft;SetCapture(panel);
            }
        }
        return;
    }
    if(y>=117&&y<=147){
        if(x<94)pickerAddGap();else if(x<176)pickerDelete();
        else if(x<288&&pickerInterior()){picker.typing=2;picker.selectAll=1;InvalidateRect(panel,NULL,FALSE);}
        else if(x>=296&&x<374)pickerStep(-1);else if(x>=382)pickerStep(1);
        return;
    }
    if((y>=153&&y<=292)||(y>=300&&y<=330)){
        picker.drag=y<300?1:2;SetCapture(panel);pickerMove(x,y);
    }else if(x>=68&&x<208&&y>=344&&y<380){
        picker.typing=1;picker.selectAll=1;pickerUpdateHex();InvalidateRect(panel,NULL,FALSE);
    }else if(y>=393&&y<=427){
        int i=clamp((x-12)/42,0,(int)ARRAYSIZE(swatches)-1);
        pickerSetColor(swatches[i]);pickerUpdateHex();
    }
}
// Copy only an exact six-digit color, with an optional leading hash.
static void pickerPaste(void) {
    if(!OpenClipboard(panel))return;
    HANDLE data=GetClipboardData(CF_UNICODETEXT);
    const WCHAR *p=data?GlobalLock(data):NULL;
    if(p){
        size_t n=GlobalSize(data)/sizeof(WCHAR),start=n&&p[0]=='#';
        if(n>=start+7&&p[start+6]==0){
            char digits[7]={0};int i=0;
            for(;i<6;i++){WCHAR ch=p[start+i];if(ch>127||!ch||!strchr("0123456789abcdefABCDEF",ch))break;digits[i]=(char)ch;}
            if(i==6)strcpy(picker.hex,digits);
        }
        GlobalUnlock(data);
    }
    CloseClipboard();
}
static void pickerKey(int key) {
    if(key==VK_ESCAPE){pickerClose(0);return;}
    if(key==VK_RETURN){if(picker.typing)pickerApplyInput();else pickerClose(1);return;}
    if(key==VK_TAB){if(pickerApplyInput())pickerStep(GetKeyState(VK_SHIFT)<0?-1:1);return;}
    if(!picker.typing){
        if(key=='R')pickerFlip();
        else if(key==VK_INSERT)pickerAddGap();
        else if(key==VK_DELETE)pickerDelete();
        else if((key==VK_LEFT||key==VK_RIGHT)&&pickerInterior()){
            int step=(key==VK_LEFT?-1:1)*(GetKeyState(VK_SHIFT)<0?10:1);
            if(csg_move(&gradientDraft,picker.index,pickerPosition(picker.index)+step)){pickerUpdatePosition();pickerMark();}
        }
        return;
    }
    char *value=picker.typing==1?picker.hex:picker.percent;
    int limit=picker.typing==1?6:10;
    if(GetKeyState(VK_CONTROL)<0){
        if(key=='V'&&picker.typing==1)pickerPaste();
        else if(key=='A'){picker.selectAll=1;InvalidateRect(panel,NULL,FALSE);return;}
        else return;
    }else{
        if(key>=VK_NUMPAD0&&key<=VK_NUMPAD9)key+='0'-VK_NUMPAD0;
        if(key==VK_DECIMAL||key==VK_OEM_PERIOD)key='.';
        size_t n=picker.selectAll?0:strlen(value);
        if(key==VK_BACK||key==VK_DELETE)value[n?n-1:0]=0;
        else if(n<(size_t)limit&&((key>='0'&&key<='9')||(picker.typing==1&&key>='A'&&key<='F')||(picker.typing==2&&key=='.'))){
            value[n]=(char)key;value[n+1]=0;
        }else return;
    }
    picker.selectAll=0;
    if(picker.typing==1&&strlen(picker.hex)==6){
        unsigned long rgb=strtoul(picker.hex,NULL,16);pickerSetColor(RGB(rgb>>16,rgb>>8,rgb));
    }
    InvalidateRect(panel,NULL,FALSE);
}
