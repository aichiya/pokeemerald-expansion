LilycoveCity_House2_MapScripts::
	.byte 0

LilycoveCity_House2_EventScript_FatMan::
	setspeaker SP_NAME_SOUL
	shownpcpic2 4, 208, 127, 0
	msgbox LilycoveCity_House2_1, MSGBOX_AUTOCLOSE
	hidenpc2
	setspeaker SP_NAME_NONE
	removeobject 1
	setflag FLAG_UNUSED_0x26D
	end

LilycoveCity_House2_1:
	@ .string "贡品准备好了吗？\n要最好的果实和纯净的泉水……\l不是给GHOST吃的，\l是给那两个孩子的……\l让他们上路前，\l能尝到人世间最后一丝甜。$"
	.string "Are the offerings ready?\nWe need the finest fruits and purest spring water…\lThey're not for GHOST to eat,\lthey're for those two children…\lSo before they set off,\lthey can taste one last bit of sweetness in this world.$"
