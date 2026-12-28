#include "brow/brow.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s (%s)\n",__LINE__,#x,brow_last_error());return 1;}}while(0)
static const char* project =
"{\"version\":1,\"title\":\"C ABI\",\"state\":{\"n\":0},\"actions\":[{\"id\":\"set\",\"host\":true}],"
"\"widgets\":[{\"id\":\"btn\",\"kind\":\"button\",\"action\":\"set\"}],\"agent_actions\":[\"set\"]}";
static int handler(void* user,const char* action,const char* state,const char* params,brow_action_result* out){
    (void)state;(void)params;
    if(strcmp(action,"set")!=0)return -1;
    if(*(int*)user==1)return brow_action_set_patch(out,"{\"n\":7}");
    if(*(int*)user==2)return brow_action_set_patch(out,"{\"unknown\":9}");
    return brow_action_reject(out,"no");
}
int main(void){
    brow_app* app=NULL;char* out=NULL;int mode=1;
    CHECK(brow_abi_version()==BROW_ABI_VERSION);
    CHECK(brow_app_create(project,NULL,NULL,&app)!=0&&app==NULL);
    CHECK(brow_app_create(project,handler,&mode,&app)==0&&app);
    CHECK(brow_app_request(app,"{\"op\":\"invoke\",\"expected_rev\":0,\"preview\":true,\"call\":{\"action\":\"set\"}}",&out)==0);
    CHECK(strstr(out,"\"ok\":true"));brow_string_free(out);
    CHECK(brow_app_state(app,&out)==0);CHECK(strstr(out,"\"n\":0"));brow_string_free(out);
    CHECK(brow_app_activate(app,"btn",&out)==0);CHECK(strstr(out,"\"ok\":true"));brow_string_free(out);
    CHECK(brow_app_state(app,&out)==0);CHECK(strstr(out,"\"n\":7"));brow_string_free(out);
    mode=2;CHECK(brow_app_activate(app,"btn",&out)==0);CHECK(strstr(out,"SCHEMA_VIOLATION"));brow_string_free(out);
    mode=0;CHECK(brow_app_activate(app,"btn",&out)==0);CHECK(strstr(out,"HOST_REJECTED"));brow_string_free(out);
    CHECK(brow_app_destroy(app)==0);CHECK(brow_app_snapshot(NULL,&out)!=0&&out==NULL);
    puts("C ABI: PASS");return 0;
}
