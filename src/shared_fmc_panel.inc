    // FO view of the selected CAPT unit. Switching the keypad layout is local.
    int sharedFmcLayout = 0;
    bool sharedFmcTab(int id) {
        if (id < 386 || id > 388) return false;
        sharedFmcLayout = id - 386;
        boxes.clear(); // The same pixels now correspond to different commands.
        return true;
    }
    void sharedFmcPanel(double t, const FmcMirror::Page *p, int unit, bool canSend, const string &status) {
        const bool valid = unit >= 0 && unit < 3;
        if (!valid || !s.live(t)) p = nullptr;
        const bool ready = p && canSend && !s.host;
        box(14,103,101,26,softBlue,7);
        text(14,121,string("CAPT CDU ") + (valid ? "LRC"[unit] : '-'),blue,101,PanelFont::Medium,true);
        text(122,121,status,ready ? mint : gold,303,PanelFont::Body,true);
        button(433,101,74,ResultsStop,"Stop");

        constexpr auto screen = rgb(0x101a27);
        constexpr Color ink[]{paper,paper,rgb(0xff82ef),rgb(0x77f5a3),rgb(0x7de8fc),rgb(0xaab7c9),rgb(0x82afff)};
        box(48,138,300,220,screen,9);
        if (p) {
            // Row 14 is the CAPT scratchpad and never part of this display.
            for (int row = 0; row < 13; ++row) {
                const int y = 155 + row*16;
                for (int col = 0; col < 24; ++col) {
                    const int i = row*24+col, x = 54+col*12;
                    const auto fg = ink[p->colors[i]];
                    const bool reverse = p->effects[i] == 2;
                    if (reverse) box(x,y-12,12,15,fg);
                    if (p->symbols[i] != ' ') {
                        string symbol(1,p->symbols[i]);
                        auto style = p->sizes[i] == 2 || font.width(symbol,PanelFont::Medium) > 12
                                       ? PanelFont::Caption : PanelFont::Medium;
                        text(x,y,symbol,reverse ? screen : fg,12,style,true);
                    }
                    if (p->effects[i] == 1) box(x+1,y+1,10,1,fg);
                }
            }
        } else {
            text(56,224,"Waiting for the captain's CDU",paper,284,PanelFont::Medium,true);
            text(56,253,"Open LEGS, PROG or PERF INIT",muted,284,PanelFont::Body,true);
            text(56,272,"on the selected CAPT unit.",muted,284,PanelFont::Body,true);
        }
        text(13,381,"Check the scratchpad and press EXEC on CAPT.",dim,370,PanelFont::Body,true);

        auto key = [&](int x, int y, int w, int h, int index, const string &name) {
            box(x,y+1,w,h,ready ? shadow : slate,6);
            box(x,y,w,h,ready ? rule : slate,6);
            box(x+1,y+1,w-2,h-2,ready ? paper : slate,5);
            const auto style = w < 40 && name.size() > 1 ? PanelFont::Caption : PanelFont::Medium;
            text(x+1,y+h/2+(style == PanelFont::Caption ? 4 : 5),name,ready ? white : dim,w-2,style,true);
            if (ready) hit(x,y,w,h,SharedKeyBase+index);
        };
        // Six pairs of line keys, centred on display rows 2, 4, ..., 12.
        for (int i = 0; i < 6; ++i) {
            const string n = std::to_string(i+1);
            key(13,169+i*32,31,27,i,n+"L");
            key(352,169+i*32,31,27,6+i,n+"R");
        }

        static constexpr const char *tabs[]{"NAV","123","ABC"};
        box(390,138,117,28,slate,7);
        for (int i = 0; i < 3; ++i) {
            const int x = 390+i*39;
            const bool selected = sharedFmcLayout == i;
            if (selected) box(x,138,39,28,blue,7);
            text(x,156,tabs[i],selected ? paper : dim,39,PanelFont::Caption,true);
            hit(x,138,39,28,386+i);
        }
        if (sharedFmcLayout == 0) {
            static constexpr const char *nav[]{"LEGS","PROG","RTE","VNAV","INIT","DEP","FIX","HOLD",
                                               "PREV","NEXT","DEL","CLR"};
            for (int i = 0; i < 12; ++i)
                key(390+i%2*61,174+i/2*36,56,30,i < 10 ? 12+i : 52+i,nav[i]);
        } else if (sharedFmcLayout == 1) {
            static constexpr int numbers[]{49,50,51,52,53,54,55,56,57,58,48,60,59,61,62};
            static constexpr const char *names[]{"1","2","3","4","5","6","7","8","9",".","0","+/-","/","SP","DEL"};
            for (int i = 0; i < 15; ++i)
                key(390+i%3*40,174+i/3*36,37,30,numbers[i],names[i]);
            key(390,354,117,30,63,"CLR");
        } else {
            for (int i = 0; i < 26; ++i)
                key(390+i%4*30,174+i/4*31,27,25,22+i,string(1,char('A'+i)));
            key(450,360,27,25,61,"SP");
            key(480,360,27,25,63,"CLR");
        }
    }
