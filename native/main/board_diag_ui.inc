/* Included in the LVGL owner; uses its existing LCD and touch callbacks. */
enum { DIAG_SCREEN, DIAG_TOUCH, DIAG_MEMORY, DIAG_POWER, DIAG_SOUND, DIAG_MIC, DIAG_SD };
static const struct { const char *label; int kind; } diag_rows[]={
    {"Экран",DIAG_SCREEN}, {"Сенсор",DIAG_TOUCH}, {"Память",DIAG_MEMORY},
    {"Питание",DIAG_POWER}, {"Звук",DIAG_SOUND}, {"Микрофон",DIAG_MIC}, {"microSD",DIAG_SD},
};
static lv_obj_t *diag_detail, *diag_title, *diag_info, *diag_colors, *diag_cross[2], *diag_mirror;
static bool diag_lcd_mirrored;
static int diag_kind=-1;
static int diag_status=-1;

static void diag_notice(const char *text)
{
    if(strcmp(lv_label_get_text(diag_info),text))lv_label_set_text(diag_info,text);
}
static bool diag_lcd_flip(bool flip)
{
#if CONFIG_MEDVE_NATIVE_AMOLED
    (void)flip;
    return false;
#else
    /* Portrait MADCTL used by main.c: only MX changes, BGR stays set. */
    const uint8_t bits=flip?0x08:0x48;
    if(send_cmd(0x36)!=ESP_OK || send_param4(&bits,1)!=ESP_OK)return false;
    diag_lcd_mirrored=flip;
    return true;
#endif
}
static void diag_leave(lv_event_t *event)
{
    (void)event;
    if(diag_lcd_mirrored && !diag_lcd_flip(false)) {
        diag_notice("Не удалось вернуть LCD.\nНажми «Назад» ещё раз.");
        return;
    }
    diag_touch_mode=false;
    diag_touch_mirror=false;
    diag_touch_down=false;
    diag_kind=-1;
    lv_screen_load(screen_diag);
}
static void diag_flip(lv_event_t *event)
{
    (void)event;
    if(diag_kind==DIAG_SCREEN) {
        if(!diag_lcd_flip(!diag_lcd_mirrored)) {
            diag_notice("Ошибка команды LCD");
            return;
        }
        diag_notice(diag_lcd_mirrored?"RGB565: MX выкл.":"RGB565: MX вкл.");
        lv_obj_invalidate(diag_detail);
    } else if(diag_kind==DIAG_TOUCH) {
        diag_touch_mirror=!diag_touch_mirror;
        diag_touch_down=false;
    }
}
static void diag_poll(void)
{
    if(lv_screen_active()!=diag_detail)return;
    char line[150];
    if(diag_kind==DIAG_TOUCH) {
        for(unsigned i=0;i<2;++i) {
            if(diag_touch_down)lv_obj_remove_flag(diag_cross[i],LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(diag_cross[i],LV_OBJ_FLAG_HIDDEN);
        }
        if(diag_touch_down) {
            int x=diag_touch_x, y=diag_touch_y;
            if(x<8)x=8;
            if(x>=BOARD_LCD_WIDTH-8)x=BOARD_LCD_WIDTH-9;
            if(y<8)y=8;
            if(y>=BOARD_LCD_HEIGHT-8)y=BOARD_LCD_HEIGHT-9;
            lv_obj_set_pos(diag_cross[0],x-8,y);
            lv_obj_set_pos(diag_cross[1],x,y-8);
            snprintf(line,sizeof line,"X=%d  Y=%d\nX: %s · ошибки I2C: %lu",
                     (int)diag_touch_x,(int)diag_touch_y,diag_touch_mirror?"зеркало":"обычный",
                     (unsigned long)touch_reads_failed);
        } else snprintf(line,sizeof line,"Веди пальцем до краёв\nX: %s · ошибки I2C: %lu",
                        diag_touch_mirror?"зеркало":"обычный",(unsigned long)touch_reads_failed);
        diag_notice(line);
    } else if(diag_kind==DIAG_SOUND && diag_status!=(int)medve_audio_diag_state()) {
        diag_status=medve_audio_diag_state();
        const char *lines[]={"Звук недоступен в этом билде.","Тон не поставлен в очередь.\nПопробуй ещё раз.",
                            "Тон 880 Гц: воспроизведение…","Тон 880 Гц выведен.\nСлышимость проверь на слух.",
                            "Звук: ошибка ES8311/I2S.\nСм. USB-журнал."};
        diag_notice(lines[diag_status]);
    }
#if !CONFIG_MEDVE_NATIVE_AMOLED
    else if(diag_kind==DIAG_SD && diag_status!=(int)medve_sd_diag_state()) {
        diag_status=medve_sd_diag_state();
        const char *lines[]={"microSD: тест не запущен","microSD: читаю первый сектор…",
                             "microSD: считано 512 Б.\nБез записи и монтирования.","microSD: нет ответа.\nСм. USB-журнал."};
        diag_notice(lines[diag_status]);
    }
#endif
}
static void diag_select(lv_event_t *event)
{
    const int *choice=lv_event_get_user_data(event);
    if(!choice)return;
    diag_kind=*choice;
    diag_status=-1;
    diag_touch_mode=diag_kind==DIAG_TOUCH;
    diag_touch_down=false;
    diag_touch_mirror=false;
    lv_label_set_text(diag_title,diag_rows[diag_kind].label);
    if(diag_kind==DIAG_SCREEN)lv_obj_remove_flag(diag_colors,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(diag_colors,LV_OBJ_FLAG_HIDDEN);
    for(unsigned i=0;i<2;++i)lv_obj_add_flag(diag_cross[i],LV_OBJ_FLAG_HIDDEN);
#if CONFIG_MEDVE_NATIVE_AMOLED
    if(diag_kind==DIAG_TOUCH)
#else
    if(diag_kind==DIAG_SCREEN || diag_kind==DIAG_TOUCH)
#endif
        lv_obj_remove_flag(diag_mirror,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(diag_mirror,LV_OBJ_FLAG_HIDDEN);
    char line[150];
    switch(diag_kind) {
    case DIAG_SCREEN:
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
        diag_notice("CO5300 · RGB565");
#elif CONFIG_MEDVE_NATIVE_AMOLED_V1
        diag_notice("SH8601 · RGB565");
#else
        diag_notice("RGB565: MX вкл.");
#endif
        break;
    case DIAG_TOUCH: diag_notice("Веди пальцем до краёв");break;
    case DIAG_MEMORY:
        snprintf(line,sizeof line,"Свободно RAM: %lu КБ\nСвободно PSRAM: %lu КБ",
          (unsigned long)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)/1024),
          (unsigned long)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024));
        diag_notice(line);
        break;
    case DIAG_POWER: {
#if CONFIG_MEDVE_NATIVE_AMOLED
        diag_notice("Чтение батареи не включено.");
#else
        medve_board_battery_t reading;
        if(!medve_board_battery_init() || !medve_board_battery_read(&reading) || !reading.calibrated)
            diag_notice("Питание: нет данных");
        else {
            snprintf(line,sizeof line,"На входе АКБ: %u,%03u В\nБез оценки заряда",
                     reading.millivolts/1000u,reading.millivolts%1000u);
            diag_notice(line);
        }
#endif
        break;
    }
    case DIAG_SOUND:
        if(!medve_audio_diag_start() && medve_audio_diag_state()==MEDVE_DIAG_AUDIO_SENT) {
            diag_notice("Очередь звука занята.\nПопробуй ещё раз.");
            diag_status=MEDVE_DIAG_AUDIO_SENT;
        }
        break;
    case DIAG_MIC: diag_notice("Микрофон: недоступен.\nЗахват не включён.");break;
    case DIAG_SD:
#if CONFIG_MEDVE_NATIVE_AMOLED
        diag_notice("microSD: тест отключён.");
#else
        (void)medve_sd_diag_start();
#endif
        break;
    default: return;
    }
    lv_screen_load(diag_detail);
    diag_poll();
}
static lv_obj_t *diag_button(lv_obj_t *parent,const char *label,int y,int h,
                             lv_event_cb_t event,void *arg)
{
    lv_obj_t *button=lv_button_create(parent);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    const int width=344;
#else
    const int width=216;
#endif
    lv_obj_set_size(button,width,h);
    lv_obj_align(button,LV_ALIGN_TOP_MID,0,y);
    lv_obj_set_style_bg_color(button,lv_color_hex(0x0f766e),0);
    lv_obj_t *caption=make_label(button,label,width-16);
    medve_touch_caption(button,caption,width);
    lv_obj_center(caption);
    lv_obj_add_event_cb(button,event,LV_EVENT_CLICKED,arg);
    return button;
}
static void diag_pages(void)
{
    lv_obj_remove_flag(screen_diag,LV_OBJ_FLAG_SCROLLABLE);
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    lv_obj_t *heading=make_label(screen_diag,"Диагностика",344);
    lv_obj_set_style_text_font(heading,MEDVE_TOUCH_FONT,0);
    lv_obj_align(heading,LV_ALIGN_TOP_MID,0,0);
    for(unsigned i=0;i<sizeof diag_rows/sizeof *diag_rows;++i) {
        lv_obj_t *row=diag_button(screen_diag,diag_rows[i].label,36+78*(int)(i/2),68,
                                  diag_select,(void *)&diag_rows[i].kind);
        lv_obj_set_width(row,164);
        lv_obj_set_width(lv_obj_get_child(row,0),154);
        lv_obj_set_x(row,(i&1)?90:-90);
    }
    (void)diag_button(screen_diag,"Назад",363,64,back_cb,NULL);
#else
    lv_obj_align(make_label(screen_diag,"Диагностика",224),LV_ALIGN_TOP_MID,0,0);
    for(unsigned i=0;i<sizeof diag_rows/sizeof *diag_rows;++i)
        (void)diag_button(screen_diag,diag_rows[i].label,30+33*(int)i,29,
                          diag_select,(void *)&diag_rows[i].kind);
    (void)diag_button(screen_diag,"Назад",268,34,back_cb,NULL);
#endif
    diag_detail=make_page();
    lv_obj_remove_flag(diag_detail,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(diag_detail,0,0);
    diag_colors=lv_obj_create(diag_detail);
    lv_obj_set_style_pad_all(diag_colors,0,0);
    lv_obj_set_style_radius(diag_colors,0,0);
    lv_obj_set_style_border_width(diag_colors,0,0);
    lv_obj_remove_flag(diag_colors,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(diag_colors,0,32);
    lv_obj_set_size(diag_colors,BOARD_LCD_WIDTH,190);
    const uint32_t rgb[]={0xff0000,0x00ff00,0x0000ff};
    for(unsigned i=0;i<3;++i) {
        lv_obj_t *bar=lv_obj_create(diag_colors);
        const int x=BOARD_LCD_WIDTH*(int)i/3;
        const int end=BOARD_LCD_WIDTH*((int)i+1)/3;
        lv_obj_set_pos(bar,x,0);
        lv_obj_set_size(bar,end-x,190);
        lv_obj_set_style_bg_color(bar,lv_color_hex(rgb[i]),0);
        lv_obj_set_style_border_width(bar,0,0);
        lv_obj_set_style_radius(bar,0,0);
        lv_obj_remove_flag(bar,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    }
#if CONFIG_MEDVE_NATIVE_AMOLED_V2
    diag_title=make_label(diag_detail,"",344);
    lv_obj_set_style_text_font(diag_title,MEDVE_TOUCH_FONT,0);
    lv_obj_align(diag_title,LV_ALIGN_TOP_MID,0,6);
    diag_info=make_label(diag_detail,"",344);
    lv_obj_set_style_text_font(diag_info,MEDVE_TOUCH_FONT,0);
    lv_obj_align(diag_info,LV_ALIGN_TOP_MID,0,231);
    diag_mirror=diag_button(diag_detail,"Отразить по X",300,64,diag_flip,NULL);
    (void)diag_button(diag_detail,"Назад",375,64,diag_leave,NULL);
#else
    diag_title=make_label(diag_detail,"",220);
    lv_obj_align(diag_title,LV_ALIGN_TOP_MID,0,6);
    diag_info=make_label(diag_detail,"",224);
    lv_obj_align(diag_info,LV_ALIGN_TOP_MID,0,223);
    diag_mirror=diag_button(diag_detail,"Отразить по X",255,27,diag_flip,NULL);
    (void)diag_button(diag_detail,"Назад",285,30,diag_leave,NULL);
#endif
    for(unsigned i=0;i<2;++i) {
        diag_cross[i]=lv_obj_create(diag_detail);
        lv_obj_remove_flag(diag_cross[i],LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(diag_cross[i],lv_color_hex(0xfb7185),0);
        lv_obj_set_style_border_width(diag_cross[i],0,0);
        lv_obj_set_size(diag_cross[i],i?2:17,i?17:2);
    }
}
