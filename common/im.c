#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <fcntl.h>

#include "common.h"
#include "ui.h"

#include "im.h"
#include "xim.h"
#include "translate.h"

static char *eim_get_config(const char *section,const char *key)
{
	static char ret[512];
	char *tmp;
	
	if(section==NULL)
	{
		tmp=y_im_get_im_config_string(im.Index,key);
	}
	else
	{
		tmp=y_im_get_config_string(section,key);
	}
	if(!tmp)
		return NULL;
	if(strlen(tmp)>=sizeof(ret)-1)
	{
		l_free(tmp);
		return NULL;
	}
	strcpy(ret,tmp);
	l_free(tmp);

	return ret;
}



static void eim_beep(int c)
{
	if((im.Beep & (1<<c))!=0)
		y_ui_beep(c);
}

static int eim_get_key(const char *s)
{
	return y_im_str_to_key(s,NULL);
}

static int eim_callback(int index,...)
{
	va_list ap;
	int res=-1;
	va_start(ap,index);
	switch(index){
		case EIM_CALLBACK_ASYNC_WRITE_FILE:
		{
			const char *file=va_arg(ap,const char *);
			LString *data=va_arg(ap,LString*);
			bool backup=va_arg(ap,int);
			res=y_im_async_write_file(file,data,backup);
			break;
		}
		case EIM_CALLBACK_SELECT_KEY:
		{
			int key=va_arg(ap,int);
			if(!key)
			{
				const char *keys=va_arg(ap,const char*);
				va_end(ap);
				if(!keys)
					return -1;
				for(int i=0;keys[i]!=0;i++)
				{
					int index=y_im_check_select(keys[i],0xf);
					if(index>=0)
						return index+1;
				}
				return -1;
			}
			va_end(ap);
			int index=y_im_check_select(key,0xf);
			if(index<0)
				return -1;
			return index+1;
		}
		case EIM_CALLBACK_SET_ASSIST_CODE:
		{
			const char *code=va_arg(ap,const char *);
			if(code==NULL || !code[0])
			{
				im.AssistCode[0]=0;
				break;
			}
			else if(strlen(code)>sizeof(im.AssistCode)-1)
			{
				res=-1;
				break;
			}
			strcpy(im.AssistCode,code);
			break;
		}
	}
	va_end(ap);
	return res;
}

int InitExtraIM(IM *im,EXTRA_IM *eim,const char *arg)
{
	eim->CodeInput=im->CodeInputEngine;
	eim->StringGet=im->StringGetEngine;
	eim->CandTable=im->CandTableEngine;
	eim->CodeTips=im->CodeTipsEngine;
	eim->GetSelect=y_ui.get_select;
	eim->GetPath=y_im_get_path;
	eim->CandWordMax=im->CandWord;
	eim->CandWordMaxReal=im->CandWord;
	eim->CaretPos=-1;
	eim->GetConfig=eim_get_config;
	eim->GetKey=eim_get_key;
	eim->OpenFile=(void*)y_im_open_file;
	eim->SendString=(void*)y_xim_send_string2;
	eim->Beep=eim_beep;
	eim->QueryHistory=y_im_history_query;
	eim->GetLast=y_im_history_get_last;
	eim->ShowTip=y_ui.show_tip;
	eim->Translate=y_translate_get;
	eim->Log=YongLogWrite;
	eim->Callback=eim_callback;
	
	if(eim->Flag & IM_FLAG_ASYNC)
	{
		eim->Request=y_ui.request;
	}

	// wait async write file done, avoid load old file
	y_im_async_wait(500);

	if(eim->Init(arg))
	{
		printf("eim: init %s fail\n",eim->Name);
		return -1;
	}

	return 0;
}

int y_im_load_extra(IM *im,const char *name)
{
	EXTRA_IM *eim;
	const char *p;
	CONNECT_ID id={.dummy=1};
	
#ifdef CFG_XIM_WEBIM
	extern EXTRA_IM EIM;
	eim=&EIM;
#else
	p=y_im_get_config_data(name,"engine");
	if(!p)
	{
		printf("eim: im can't found config %s\n",name);
		return -1;
	}
	if(im->eim && im->handle)
	{
		im->eim->Destroy();
		im->eim=NULL;
		l_dlclose(im->handle);
		im->handle=NULL;
	}
	im->handle=y_im_module_open(p);
	if(!im->handle)
	{
		printf("eim: open %s fail\n",p);
		y_ui_show_tip(YT("\xbc\xd3\xd4\xd8\xb6\xaf\xcc\xac\xbf\xe2%\x73\xca\xa7\xb0\xdc"/*加载动态库%s失败*/),p);
		return -1;
	}
	if(!(eim=l_dlsym(im->handle,"EIM")) ||
		!eim || !eim->Init)
	{
		printf("eim: bad im\n");
		l_dlclose(im->handle);
		im->handle=NULL;
		return -1;
	}
#endif
	im->eim=eim;

	p=y_im_get_config_data(name,"arg");
	if(InitExtraIM(im,eim,p))
	{
		l_dlclose(im->handle);
		im->handle=NULL;
		im->eim=NULL;
		return -1;
	}
	id.lang=LANG_CN;
	p=y_im_get_config_data(name,"biaodian");
	if(p && !strcmp(p,"en"))
	{
		im->Biaodian=LANG_EN;
		id.biaodian=LANG_EN;
	}
	else
	{
		im->Biaodian=LANG_CN;
		id.biaodian=LANG_CN;
	}
	p=y_im_get_config_data(name,"corner");
	if(p && !strcmp(p,"full"))
	{
		id.corner=CORNER_FULL;
	}
	else
	{
		id.corner=CORNER_HALF;
	}
	im->Trad=y_im_get_config_int(name,"trad");
	im->TradDef=y_im_get_config_int("IM","s2t")?!im->Trad:im->Trad;
	id.trad=im->TradDef;
	im->Bing=y_im_get_config_int(name,"bing");
	if(im->Bing)
	{
		im->BingSkip[0]=140;im->BingSkip[1]=100;
		p=y_im_get_config_data(name,"bing_p");
		if(p)
		{
			int skip1,skip2;
			int ret=l_sscanf(p,"%d %d",&skip1,&skip2);
			if(ret==2)
			{
				im->BingSkip[0]=skip1;
				im->BingSkip[1]=skip2;
			}
		}
	}
	im->Beep=0;
	p=y_im_get_config_data(name,"beep");
	if(p)
	{
		if(strstr(p,"empty"))
			im->Beep|=1<<YONG_BEEP_EMPTY;
		if(strstr(p,"multi"))
			im->Beep|=1<<YONG_BEEP_MULTI;
	}
	y_xim_put_connect(&id);
	YongUpdateMain(&id);
	return 0;
}

int LoadExtraIM(IM *im,const char *fn)
{
	if(im->CandWord<2 || im->CandWord>10)
		im->CandWord=5;
	im->EnglishMode=0;
	
	return y_im_load_extra(im,fn);
}

static const char fullchar[][3]=
{
	"\xa1\xa1"/*　*/,"\xa3\xa1"/*！*/,"\xa1\xb1"/*”*/,"\xa3\xa3"/*＃*/,"\xa1\xe7"/*＄*/,
	"\xa3\xa5"/*％*/,"\xa3\xa6"/*＆*/,"\xa1\xaf"/*’*/,"\xa3\xa8"/*（*/,"\xa3\xa9"/*）*/,
	"\xa3\xaa"/*＊*/,"\xa3\xab"/*＋*/,"\xa3\xac"/*，*/,"\xa3\xad"/*－*/,"\xa3\xae"/*．*/,
	"\xa3\xaf"/*／*/,"\xa3\xb0"/*０*/,"\xa3\xb1"/*１*/,"\xa3\xb2"/*２*/,"\xa3\xb3"/*３*/,
	"\xa3\xb4"/*４*/,"\xa3\xb5"/*５*/,"\xa3\xb6"/*６*/,"\xa3\xb7"/*７*/,"\xa3\xb8"/*８*/,
	"\xa3\xb9"/*９*/,"\xa3\xba"/*：*/,"\xa3\xbb"/*；*/,"\xa3\xbc"/*＜*/,"\xa3\xbd"/*＝*/,
	"\xa3\xbe"/*＞*/,"\xa3\xbf"/*？*/,"\xa3\xc0"/*＠*/,"\xa3\xc1"/*Ａ*/,"\xa3\xc2"/*Ｂ*/,
	"\xa3\xc3"/*Ｃ*/,"\xa3\xc4"/*Ｄ*/,"\xa3\xc5"/*Ｅ*/,"\xa3\xc6"/*Ｆ*/,"\xa3\xc7"/*Ｇ*/,
	"\xa3\xc8"/*Ｈ*/,"\xa3\xc9"/*Ｉ*/,"\xa3\xca"/*Ｊ*/,"\xa3\xcb"/*Ｋ*/,"\xa3\xcc"/*Ｌ*/,
	"\xa3\xcd"/*Ｍ*/,"\xa3\xce"/*Ｎ*/,"\xa3\xcf"/*Ｏ*/,"\xa3\xd0"/*Ｐ*/,"\xa3\xd1"/*Ｑ*/,
	"\xa3\xd2"/*Ｒ*/,"\xa3\xd3"/*Ｓ*/,"\xa3\xd4"/*Ｔ*/,"\xa3\xd5"/*Ｕ*/,"\xa3\xd6"/*Ｖ*/,
	"\xa3\xd7"/*Ｗ*/,"\xa3\xd8"/*Ｘ*/,"\xa3\xd9"/*Ｙ*/,"\xa3\xda"/*Ｚ*/,"\xa1\xb2"/*〔*/,
	"\xa3\xdc"/*＼*/,"\xa1\xb3"/*〕*/,"\xa6\xe4"/*︿*/,"\xa3\xdf"/*＿*/,"\xa3\xe0"/*‘*/,
	"\xa3\xe1"/*ａ*/,"\xa3\xe2"/*ｂ*/,"\xa3\xe3"/*ｃ*/,"\xa3\xe4"/*ｄ*/,"\xa3\xe5"/*ｅ*/,
	"\xa3\xe6"/*ｆ*/,"\xa3\xe7"/*ｇ*/,"\xa3\xe8"/*ｈ*/,"\xa3\xe9"/*ｉ*/,"\xa3\xea"/*ｊ*/,
	"\xa3\xeb"/*ｋ*/,"\xa3\xec"/*ｌ*/,"\xa3\xed"/*ｍ*/,"\xa3\xee"/*ｎ*/,"\xa3\xef"/*ｏ*/,
	"\xa3\xf0"/*ｐ*/,"\xa3\xf1"/*ｑ*/,"\xa3\xf2"/*ｒ*/,"\xa3\xf3"/*ｓ*/,"\xa3\xf4"/*ｔ*/,
	"\xa3\xf5"/*ｕ*/,"\xa3\xf6"/*ｖ*/,"\xa3\xf7"/*ｗ*/,"\xa3\xf8"/*ｘ*/,"\xa3\xf9"/*ｙ*/,
	"\xa3\xfa"/*ｚ*/,"\xa3\xfb"/*｛*/,"\xa3\xfc"/*｜*/,"\xa3\xfd"/*｝*/,"\xa1\xab"/*～*/,
};

const char *YongFullChar(int key)
{
	if(key < ' ' || key > '~')
		return NULL;
	return fullchar[key-' '];
}

typedef struct{
	char punc[2][11];
	int8_t which;
}PUNC_ITEM;
static char punc[32]=".,?\":;'<>\\!@$^*_()[]&";
static const PUNC_ITEM _PUNC[32]={
	{{"\xa1\xa3"/*。*/,""},-1},
	{{"\xa3\xac"/*，*/,""},-1},
	{{"\xa3\xbf"/*？*/,""},-1},
	{{"\xa1\xb0"/*“*/,"\xa1\xb1"/*”*/},0},
	{{"\xa3\xba"/*：*/,""},-1},
	{{"\xa3\xbb"/*；*/,""},-1},
	{{"\xa1\xae"/*‘*/,"\xa1\xaf"/*’*/},0},
	{{"\xa1\xb6"/*《*/,""},-1},
	{{"\xa1\xb7"/*》*/,""},-1},
	{{"\xa1\xa2"/*、*/,""},-1},
	{{"\xa3\xa1"/*！*/,""},-1},
	{{"@",""},-1},
	{{"\xa3\xa4"/*￥*/,""},-1},
	{{"\xa1\xad\xa1\xad"/*……*/,""},-1},
	{{"\xa1\xc1"/*×*/,""},-1},
	{{"\xa1\xaa\xa1\xaa"/*——*/,""},-1},
	{{"\xa3\xa8"/*（*/,""},-1},
	{{"\xa3\xa9"/*）*/,""},-1},
	{{"\xa1\xbe"/*【*/,"\xa1\xbf"/*】*/},0},
	{{"\xa1\xb8"/*「*/,"\xa1\xb9"/*」*/},0},
	{{"\xa1\xa4"/*·*/,""},-1},
};
static PUNC_ITEM *PUNC;

void y_im_load_punc(void)
{
	char filename[256];

	/* remove append biaodian first */
	memset(punc+21,0,sizeof(punc)-21);
	l_free(PUNC);
	PUNC=l_memdup(_PUNC,sizeof(_PUNC));

	char *bd_file=y_im_get_config_string("IM","biaodian");
	strcpy(filename,bd_file?bd_file:"bd.txt");
	if(bd_file) l_free(bd_file);

	for(int i=0;i<2;i++)
	{
		FILE *fp=l_file_open(filename,"rb",y_im_get_path(i==0?"DATA":"HOME"),NULL);
		if(!fp) continue;
		if(l_filep_size(fp)<=2)
		{
			fclose(fp);
			continue;
		}
		char temp[256];
		while(fgets(temp,sizeof(temp),fp))
		{
			char code[8],bd1[11],bd2[8];
			char *p;
			int ret;
			if(temp[0]=='#') continue;
			ret=l_sscanf(temp,"%8s %11s %8s",code,bd1,bd2);
			if(ret<2)
			{
				break;
			}
			if(ret==2) bd2[0]=0;
			if(strlen(code)!=1 || strlen(bd1)>10 || strlen(bd2)>4)
			{
				break;
			}
			if(code[0]<=0x20 || code[0]>=0x7f)
			{
				break;
			}
			p=strchr(punc,code[0]);
			if(p) ret=p-punc;
			else ret=strlen(punc);
			if(ret>=31) break;
			punc[ret]=code[0];
			strcpy(PUNC[ret].punc[0],bd1);
			strcpy(PUNC[ret].punc[1],bd2);
			PUNC[ret].which=bd2[0]?0:-1;
		}
		fclose(fp);
	}
}

const char *YongGetPunc(int key,int bd,int peek)
{
	static char bd_en[2];
	char *t;
	int i;
	key&=~KEYM_SHIFT;
	if(key>=0x7f)
		return NULL;
	t=strchr(punc,(char)key);
	if(!t)
		return NULL;
	i=(int)(t-punc);
	if(!strcmp(PUNC[i].punc[0],"NONE"))
		return NULL;
	if(bd==LANG_EN)
	{
		bd_en[0]=(char)key;
		return bd_en;
	}
	switch(PUNC[i].which)
	{
		case 0:
			if(!peek) PUNC[i].which=1;
			t=PUNC[i].punc[0];
			break;
		case 1:
			if(!peek) PUNC[i].which=0;
			t=PUNC[i].punc[1];
			break;
		case -1:
			t=PUNC[i].punc[0];
			break;
	}
	return t;
}

