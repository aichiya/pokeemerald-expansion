CeruleanCity_Mart_Frlg_MapScripts::
	.byte 0

CeruleanCity_Mart_EventScript_Youngster::
	msgbox CeruleanCity_Mart_Text_RepelWorksOnWeakMons, MSGBOX_NPC
	end

CeruleanCity_Mart_EventScript_Woman::
	msgbox CeruleanCity_Mart_Text_DoYouKnowAboutRareCandy, MSGBOX_NPC
	end

CeruleanCity_Mart_EventScript_Clerk::
	lock
	faceplayer
	message gText_HowMayIServeYou
	waitmessage
	pokemart CeruleanCity_Mart_Items
	msgbox gText_PleaseComeAgain
	release
	end

	.align 2
CeruleanCity_Mart_Items::
	.2byte ITEM_POKE_BALL
	.2byte ITEM_SUPER_POTION
	.2byte ITEM_POTION
	.2byte ITEM_ANTIDOTE
	.2byte ITEM_PARALYZE_HEAL
	.2byte ITEM_AWAKENING
	.2byte ITEM_BURN_HEAL
	.2byte ITEM_ESCAPE_ROPE
	.2byte ITEM_REPEL
	.2byte ITEM_NONE
	release
	end

CeruleanCity_Mart_Text_RepelWorksOnWeakMons::
	.string "[Repel] not only keeps bugs away,\n"
	.string "it also works on weak D★Frag.\p"
	.string "Put your strongest D★Frag at the\n"
	.string "left of the D★Frag [List].\p"
	.string "If your first D★Frag is strong,\n"
	.string "[Repel]'s effect is boosted.$"

CeruleanCity_Mart_Text_DoYouKnowAboutRareCandy::
	.string "Do you know about [Rare Candy]?\n"
	.string "They don't sell it in shops.\p"
	.string "I think it makes D★Frag grow\n"
	.string "very quickly all of a sudden.$"
