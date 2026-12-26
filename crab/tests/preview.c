#define main orig_main
#include "render_main.c"
#undef main
#include "mascot.h"
#include "msg_parse.h"
#include "token_line.h"
static int64_t fake; int64_t net_time_local_s(void){return fake;}
static void run(int ms){static int c;for(int i=0;i<ms/10;i++){lv_tick_inc(10);lv_timer_handler();if(++c%100==0){fake++;usage_view_tick_1s();}}}
static int n; static const char *dir; static void shot(void){char p[200];usage_view_set_ages(0,0);run(100);snprintf(p,200,"%s/%03d.ppm",dir,n++);write_ppm(p);}
static void act(int a){usage_view_set_activity((enum usage_activity)a);}
int main(int c,char**v){static uint8_t buf[SCR_W*40*2];dir=v[1];
 struct theme_custom t={.c={0x0A1622,0xFFF8EC,0x2FBF71,0xFFC94D,0x2FBF71,0xFFC94D,0xFF4D4D},.w=THEME_W_THICK,.flat=false,.dot=true,.by_gauge=true};
 fake=1797960120;lv_init();lv_display_t*d=lv_display_create(SCR_W,SCR_H);lv_display_set_flush_cb(d,flush_cb);lv_display_set_buffers(d,buf,NULL,sizeof buf,LV_DISPLAY_RENDER_MODE_PARTIAL);
 if(!theme_select_custom(&t))return 1;usage_view_set_focus(false,false);usage_view_init();settle();usage_view_set_status(USAGE_STATUS_OK);usage_view_set_provider1("claude");
 usage_view_update(38,9000,52,250000);act(1);usage_view_set_clock(17,22);
 token_line_msg("{\"t\":\"tok\",\"p\":\"claude\",\"d\":3120456,\"m\":84210333,\"y\":1310447120,\"mo\":12,\"yr\":2026,\"part\":1}");usage_view_tokens();run(1500);
 lv_obj_t *scr=lv_screen_active();
#define G() lv_obj_send_event(lv_obj_get_child(scr,-1),LV_EVENT_SHORT_CLICKED,NULL)
 mascot_setup("Alex","",-1,-1,false,true);
 for(int i=0;i<12;i++){mascot_test(20+i);run(13000);shot();mascot_test(9);run(300);if(i==0||i==11)shot();run(5000);}
 usage_view_update(38,9000,52,250000);
 /* learn a rate: work while the dial climbs */
 act(2);for(int i=0;i<16;i++){usage_view_update(38+i/2,9000-90*i,52+i/4,250000);run(90000);}
 struct msg_srow r={.i=0,.n=1,.tot=1,.pg=0,.pv='c',.cx=83};usage_view_set_srow(&r,0);run(200);
 static const char*k[]={"Fuel","Today","Chat","Found","Try","filling"};
 for(int i=0;i<6;i++){for(int t=0;t<400;t++){run(300);lv_obj_t*sc=lv_screen_active();bool hit=false;for(uint32_t c=0;c<lv_obj_get_child_count(sc);c++){lv_obj_t*o=lv_obj_get_child(sc,c);if(lv_obj_check_type(o,&lv_label_class)&&strstr(lv_label_get_text(o),k[i]))hit=true;}if(hit){shot();break;}}}
 act(1);run(300);shot();usage_view_update(30,2400,52,250000);
 for(int t=0;t<600;t++){run(300);lv_obj_t*sc=lv_screen_active();bool hit=false;for(uint32_t c=0;c<lv_obj_get_child_count(sc);c++){lv_obj_t*o=lv_obj_get_child(sc,c);if(lv_obj_check_type(o,&lv_label_class)&&strstr(lv_label_get_text(o),"unused"))hit=true;}if(hit){shot();break;}}
 act(3);run(500000);for(int t=0;t<30;t++){run(300);if(t==4||t==20)shot();}
 act(1);run(500);mascot_test(8);run(1200);shot();run(9000);
 fake+=86400-10*3600;usage_view_set_clock(7,40);run(9000);shot();fake+=15*3600;usage_view_set_clock(23,5);for(int t=0;t<3;t++){run(5200);shot();}
 static const char*W[]={"New: Baby crab!","New: Snowman!","New: Gold crab!","New: Butterfly!","Hi, Baby crab!","Hi, Butterfly!","Hi, Gold crab!","100 prompts!","5000 prompts!","Fuel: ~4h 50m","Fuel: ~55 min","Today 88% of 88%","Today 14% of 14%","Chat 100% full","Chat filling up","Try /compact","Waiting 58 min","Waiting 999h","Working 58 min","Working 999h","Done in 58 min!","Done in 999h!","Found 12 of 12","Crab level 99","88 prompts today","888 prompts!","100-day streak!","Week on track","Week full Wed","Week: 10% left","Week used up","Only 10% left!","Back at 10:58 PM","Full ~10:58 PM","24 days to Xmas","Xmas tomorrow!","Merry Xmas!","Happy New Year!","Happy Birthday!","Halloween!","Working 9h 58m","Waiting 9h 58m","Done in 9h 58m!","Feeling lucky","Hi! I'm yours!","That tickles!","Whoa, dizzy!","Auto outfit","Cowboy hat","Decorating...","Unwrapping...","Snowballing...","Percolating...","88% unused!"};
 for(unsigned i=0;i<sizeof W/sizeof*W;i++){lv_point_t z;lv_text_get_size(&z,W[i],&lv_font_montserrat_14,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);if(z.x>132)printf("TOO WIDE %d %s\n",(int)z.x,W[i]);}
 printf("%d shots\n",n);return 0;}
