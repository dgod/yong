#include "config_ui.h"

#include <assert.h>

#include "wizard_xml.c"

typedef struct{
	CUCtrl win;
	CUCtrl title;
	CUCtrl prev;
	CUCtrl next;
	CUCtrl done;
	CUCtrl im;
	CUCtrl panels[64];
	int panel_count;
	int current;
}WIZARD;

static WIZARD wizard;

static LXml *WizardLoadXml(void)
{
	return l_xml_load((const char*)config_wizard);
}

static const char *WizardSelectedIM(void)
{
	if(wizard.im)
	{
		char *val=cu_ctrl_get_self(wizard.im);
		if(val)
		{
			const char *group=l_key_file_get_data(config,"IM",val);
			l_free(val);
			if(group)
				return group;
		}
	}
	{
		char temp[32];
		const char *group;
		sprintf(temp,"%d",l_key_file_get_int(config,"IM","default"));
		group=l_key_file_get_data(config,"IM",temp);
		return group;
	}
}

static int WizardPanelVisible(CUCtrl panel)
{
	const char *im=l_xml_get_prop(panel->node,"im");
	if(!im || !im[0])
		return 1;
	{
		const char *group=WizardSelectedIM();
		return group && !strcmp(group,im);
	}
}

static int WizardFindStep(int from,int dir)
{
	int i;
	for(i=from+dir;i>=0 && i<wizard.panel_count;i+=dir)
	{
		if(WizardPanelVisible(wizard.panels[i]))
			return i;
	}
	return -1;
}

static void WizardSyncPYConfig(CUCtrl panel)
{
	CUCtrl sp=cu_ctrl_from_group(panel,"py-sp");
	if(sp)
		cu_ctrl_action_run(sp,sp->action);
}

static void WizardRealizePanel(CUCtrl p)
{
	CUCtrl c;
	CUCtrl t=NULL;
	LXmlNode *child;
	if(p->realized)
		return;
	for(child=p->node->child;child!=NULL;child=child->next)
	{
		c=cu_ctrl_new(p,child);
		if(!c) continue;
		c->next=t;
		t=c;
	}
	for(c=t;c!=NULL;c=t)
	{
		t=c->next;
		c->next=p->child;
		p->child=c;
	}
	p->realized=1;
	cu_ctrl_foreach(p,cu_init_all,NULL);
	cu_ctrl_foreach(p,cu_init_all,NULL);
	cu_ctrl_init_done(p);
}

static void WizardApplyStep(void)
{
	CUCtrl panel;
	int i;
	int has_prev;
	int has_next;
	const char *im;

	if(wizard.current<0 || wizard.current>=wizard.panel_count)
		return;
	panel=wizard.panels[wizard.current];
	WizardRealizePanel(panel);
	for(i=0;i<wizard.panel_count;i++)
	{
		cu_ctrl_show_self(wizard.panels[i],i==wizard.current);
	}
	if(wizard.title)
		cu_ctrl_set_self(wizard.title,panel->text);
	has_prev=WizardFindStep(wizard.current,-1)>=0;
	has_next=WizardFindStep(wizard.current,1)>=0;
	if(wizard.prev)
	{
		cu_ctrl_show_self(wizard.prev,has_prev);
		cu_ctrl_set_disabled(wizard.prev,!has_prev);
	}
	if(wizard.next)
	{
		cu_ctrl_show_self(wizard.next,has_next);
		cu_ctrl_set_disabled(wizard.next,!has_next);
	}
	if(wizard.done)
	{
		cu_ctrl_show_self(wizard.done,!has_next);
		cu_ctrl_set_disabled(wizard.done,has_next);
	}
	im=l_xml_get_prop(panel->node,"im");
	if(im && !strcmp(im,"pinyin"))
		WizardSyncPYConfig(panel);
}

static void WizardCollectPanels(CUCtrl win)
{
	CUCtrl c;
	int i;

	for(c=win->child;c!=NULL;c=c->next)
	{
		if(c->type==CU_PAGE && wizard.panel_count<countof(wizard.panels))
		{
			wizard.panels[wizard.panel_count++]=c;
		}
	}
	/* cu_ctrl_new 把子节点插入链表头部，这里恢复 XML 中的顺序 */
	for(i=0;i<wizard.panel_count/2;i++)
	{
		CUCtrl temp=wizard.panels[i];
		wizard.panels[i]=wizard.panels[wizard.panel_count-1-i];
		wizard.panels[wizard.panel_count-1-i]=temp;
	}
}

static void WizardActivate(CULoopArg *arg)
{
	CUCtrl win;
	int i;

	memset(&wizard,0,sizeof(wizard));
	win=cu_ctrl_new(NULL,arg->custom->root.child);
	assert(win!=NULL);
	arg->win=win;
	wizard.win=win;
	wizard.title=cu_ctrl_from_group(win,"wizard-title");
	wizard.prev=cu_ctrl_from_group(win,"wizard-prev");
	wizard.next=cu_ctrl_from_group(win,"wizard-next");
	wizard.done=cu_ctrl_from_group(win,"wizard-done");
	WizardCollectPanels(win);
	for(i=0;i<wizard.panel_count;i++)
	{
		if(!l_xml_get_prop(wizard.panels[i]->node,"im"))
		{
			WizardRealizePanel(wizard.panels[i]);
			break;
		}
	}
	wizard.im=cu_ctrl_from_group(win,"wizard-im");
	cu_ctrl_foreach(win,cu_init_all,NULL);
	cu_ctrl_foreach(win,cu_init_all,NULL);
	wizard.current=WizardFindStep(-1,1);
	WizardApplyStep();
	cu_ctrl_show_self(win,1);
}

int WizardNext(CUCtrl p,int arc,char **arg)
{
	int next;
	if(!wizard.win || wizard.current<0)
		return -1;
	next=WizardFindStep(wizard.current,1);
	if(next<0)
		return 0;
	wizard.current=next;
	WizardApplyStep();
	return 0;
}

int WizardPrev(CUCtrl p,int arc,char **arg)
{
	int prev;
	if(!wizard.win || wizard.current<0)
		return -1;
	prev=WizardFindStep(wizard.current,-1);
	if(prev<0)
		return 0;
	wizard.current=prev;
	WizardApplyStep();
	return 0;
}

int WizardMain(void)
{
	CULoopArg arg;
	custom=WizardLoadXml();
	memset(&arg,0,sizeof(arg));
	arg.custom=custom;
	arg.app_id="net.dgod.yong.config";
	cu_loop(WizardActivate,&arg);
	l_xml_free(custom);
	custom=NULL;
	return 0;
}
