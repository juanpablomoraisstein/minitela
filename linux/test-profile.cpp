#include <gtk/gtk.h>
#include <string>
static std::string selected;
static int steps;
static gboolean page_event(GtkWidget *widget,GdkEventButton *,gpointer data){(void)widget;selected=static_cast<const char*>(data);return FALSE;}
static void step_event(GtkButton *,gpointer){steps++;}
static void pump(){gint64 deadline=g_get_monotonic_time()+5*G_TIME_SPAN_SECOND;while(selected.empty() && g_get_monotonic_time()<deadline){while(g_main_context_iteration(NULL,FALSE)){}g_usleep(10000);}g_assert(!selected.empty());}
static GtkBuilder *load(){
 GError *error=nullptr;GtkBuilder *b=gtk_builder_new();g_assert(gtk_builder_add_from_file(b,"/usr/share/minitela/ui/interface.glade",&error));
 gtk_builder_get_object(b,"minitela");
 for(const char *id:{"image_event_box","weather_event_box"})g_signal_connect(gtk_builder_get_object(b,id),"button-press-event",G_CALLBACK(page_event),const_cast<char*>(id));
 g_signal_connect(gtk_builder_get_object(b,"next_image"),"clicked",G_CALLBACK(step_event),nullptr);return b;
}
static void press(GtkBuilder *b,const char *id){gboolean handled=FALSE;GdkEvent *event=gdk_event_new(GDK_BUTTON_PRESS);event->button.button=1;g_signal_emit_by_name(gtk_builder_get_object(b,id),"button-press-event",event,&handled);gdk_event_free(event);}
int main(int argc,char **argv){
 gtk_init(&argc,&argv);std::string path=std::string(g_get_user_data_dir())+"/minitela-images/display.ini";
 char *dir=g_path_get_dirname(path.c_str());g_mkdir_with_parents(dir,0700);g_free(dir);
 g_assert(g_file_set_contents(path.c_str(),"[display]\npage=image_event_box\nimage-slot=2\nrotate-pages=false\nrotate-images=false\n",-1,nullptr));
 GtkBuilder *first=load();pump();g_assert(selected=="image_event_box");g_assert_cmpint(steps,==,2);
 g_assert(!gtk_widget_get_visible(GTK_WIDGET(gtk_builder_get_object(first,"minitela"))));
 press(first,"weather_event_box");
 GKeyFile *key=g_key_file_new();g_assert(g_key_file_load_from_file(key,path.c_str(),G_KEY_FILE_NONE,nullptr));
 char *page=g_key_file_get_string(key,"display","page",nullptr);g_assert_cmpstr(page,==,"weather_event_box");g_free(page);g_key_file_unref(key);
 selected.clear();steps=0;load();pump();g_assert(selected=="weather_event_box");g_assert_cmpint(steps,==,0);
 g_print("PASS: saved image position restored in hidden UI; manual page saved durably; fresh application restores new page. No USB.\n");return 0;
}
