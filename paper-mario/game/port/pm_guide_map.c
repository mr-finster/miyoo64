#include "pm_guide_map.h"
#include "item_enum.h"
#include "enums.h"
static int id_equal(const char *a,const char *b) { while (*a && *a==*b) { a++; b++; } return *a==*b; }
struct Rule { const char *id; int kind, value, item, parakarry; };
static const struct Rule rules[]={
    {"S2",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_KMR04_Tree3_Dolly),ITEM_DOLLY,0},
    {"S34",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_IWA01_Item_Letter01),ITEM_LETTER_TO_MERLON,1},
    {"S35",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_IWA03_Item_LettertoKolorado),ITEM_LETTER_TO_KOLORADO,1},
    {"S36",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_SBK36_Tree9_Letter03),ITEM_LETTER_TO_MORT_T,0},
    {"S37",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_DRO02_Item_Letter08),ITEM_LETTER_TO_NOMADIMOUSE,0},
    {"S70",PM_GUIDE_FLAG,EVT_INDEX_OF_GAME_FLAG(GF_NOK14_HiddenPanel)},
    {"S74",PM_GUIDE_FLAG,EVT_INDEX_OF_GAME_FLAG(GF_DRO02_HiddenPanel)},
    {"S77",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_ARN02_Item_LetterFiceT),ITEM_LETTER_TO_FICE_T,0},
    {"S96",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_SBK30_Tree2_Letter02),ITEM_LETTER_TO_GOOMPA,0},
    {"S109",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_JAN01_Item_Letter11),ITEM_LETTER_TO_IGOR,0},
    {"S113",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_JAN04_Tree2_Letter04),ITEM_LETTER_TO_RUSS_T,0},
    {"S137",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_FLO17_Item_Letter09),ITEM_LETTER_TO_MINH_T,0},
    {"S151",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_SAM04_Item_Letter05),ITEM_LETTER_TO_MAYOR_PENGUIN,0},
    {"S152",PM_GUIDE_DELIVERY,EVT_INDEX_OF_GAME_FLAG(GF_SAM05_Item_Letter06),ITEM_LETTER_TO_MERLOW,0},
    {"B40",PM_GUIDE_PEACH_BADGE,ITEM_DEEP_FOCUS_A},
    {"B1",1,ITEM_POWER_JUMP}, /* ITEM_POWER_JUMP */
    {"B2",1,ITEM_CLOSE_CALL}, /* ITEM_CLOSE_CALL */
    {"B3",1,ITEM_HAMMER_THROW}, /* ITEM_HAMMER_THROW */
    {"B4",1,ITEM_SHRINK_STOMP}, /* ITEM_SHRINK_STOMP */
    {"B5",1,ITEM_ATTACK_FX_A}, /* ITEM_ATTACK_FX_A */
    {"B6",1,ITEM_PAY_OFF}, /* ITEM_PAY_OFF */
    {"B7",1,ITEM_CHILL_OUT}, /* ITEM_CHILL_OUT */
    {"B8",1,ITEM_PRETTY_LUCKY}, /* ITEM_PRETTY_LUCKY */
    {"B9",1,ITEM_FEELING_FINE}, /* ITEM_FEELING_FINE */
    {"B10",1,ITEM_DIZZY_ATTACK}, /* ITEM_DIZZY_ATTACK */
    {"B11",1,ITEM_ATTACK_FX_B}, /* ITEM_ATTACK_FX_B */
    {"B12",1,ITEM_HP_PLUS_B}, /* ITEM_HP_PLUS_B */
    {"B13",1,ITEM_HAPPY_HEART_A}, /* ITEM_HAPPY_HEART_A */
    {"B14",1,ITEM_HAPPY_FLOWER_A}, /* ITEM_HAPPY_FLOWER_A */
    {"B15",1,ITEM_PEEKABOO}, /* ITEM_PEEKABOO */
    {"B16",1,ITEM_ZAP_TAP}, /* ITEM_ZAP_TAP */
    {"B17",1,ITEM_HEART_FINDER}, /* ITEM_HEART_FINDER */
    {"B18",1,ITEM_FLOWER_FINDER}, /* ITEM_FLOWER_FINDER */
    {"B19",1,ITEM_HP_DRAIN}, /* ITEM_HP_DRAIN */
    {"B20",1,ITEM_POWER_BOUNCE}, /* ITEM_POWER_BOUNCE */
    {"B21",1,ITEM_SMASH_CHARGE}, /* ITEM_SMASH_CHARGE */
    {"B22",1,ITEM_REFUND}, /* ITEM_REFUND */
    {"B23",1,ITEM_FP_PLUS_B}, /* ITEM_FP_PLUS_B */
    {"B24",1,ITEM_MULTIBOUNCE}, /* ITEM_MULTIBOUNCE */
    {"B25",1,ITEM_D_DOWN_POUND}, /* ITEM_D_DOWN_POUND */
    {"B26",1,ITEM_SPEEDY_SPIN}, /* ITEM_SPEEDY_SPIN */
    {"B27",1,ITEM_FIRST_ATTACK}, /* ITEM_FIRST_ATTACK */
    {"B28",1,ITEM_MONEY_MONEY}, /* ITEM_MONEY_MONEY */
    {"B29",1,ITEM_FLOWER_SAVER_A}, /* ITEM_FLOWER_SAVER_A */
    {"B30",1,ITEM_POWER_PLUS_A}, /* ITEM_POWER_PLUS_A */
    {"B31",1,ITEM_DAMAGE_DODGE_B}, /* ITEM_DAMAGE_DODGE_B */
    {"B32",1,ITEM_QUAKE_HAMMER}, /* ITEM_QUAKE_HAMMER */
    {"B33",1,ITEM_ATTACK_FX_C}, /* ITEM_ATTACK_FX_C */
    {"B34",1,ITEM_SPIN_ATTACK}, /* ITEM_SPIN_ATTACK */
    {"B35",1,ITEM_RUNAWAY_PAY}, /* ITEM_RUNAWAY_PAY */
    {"B36",1,ITEM_SPIKE_SHIELD}, /* ITEM_SPIKE_SHIELD */
    {"B37",1,ITEM_SLOW_GO}, /* ITEM_SLOW_GO */
    {"B38",1,ITEM_POWER_SMASH}, /* ITEM_POWER_SMASH */
    {"B39",1,ITEM_POWER_RUSH}, /* ITEM_POWER_RUSH */
    {"B41",1,ITEM_SLEEP_STOMP}, /* ITEM_SLEEP_STOMP */
    {"B42",1,ITEM_JUMP_CHARGE}, /* ITEM_JUMP_CHARGE */
    {"B43",1,ITEM_DOUBLE_DIP}, /* ITEM_DOUBLE_DIP */
    {"B44",1,ITEM_DODGE_MASTER}, /* ITEM_DODGE_MASTER */
    {"B45",1,ITEM_ATTACK_FX_D}, /* ITEM_ATTACK_FX_D */
    {"B46",1,ITEM_HP_PLUS_A}, /* ITEM_HP_PLUS_A */
    {"B47",1,ITEM_FP_PLUS_A}, /* ITEM_FP_PLUS_A */
    {"B48",1,ITEM_QUICK_CHANGE}, /* ITEM_QUICK_CHANGE */
    {"B49",1,ITEM_D_DOWN_JUMP}, /* ITEM_D_DOWN_JUMP */
    {"B50",1,ITEM_MEGA_RUSH}, /* ITEM_MEGA_RUSH */
    {"B51",1,ITEM_SPIN_SMASH}, /* ITEM_SPIN_SMASH */
    {"B52",1,ITEM_GROUP_FOCUS}, /* ITEM_GROUP_FOCUS */
    {"B53",1,ITEM_DEEP_FOCUS_B}, /* ITEM_DEEP_FOCUS_B */
    {"B54",1,ITEM_DEFEND_PLUS_A}, /* ITEM_DEFEND_PLUS_A */
    {"B55",1,ITEM_ICE_POWER}, /* ITEM_ICE_POWER */
    {"B56",1,ITEM_POWER_PLUS_B}, /* ITEM_POWER_PLUS_B */
    {"B57",1,ITEM_I_SPY}, /* ITEM_I_SPY */
    {"B58",1,ITEM_LAST_STAND}, /* ITEM_LAST_STAND */
    {"B59",1,ITEM_ALLOR_NOTHING}, /* ITEM_ALLOR_NOTHING */
    {"B60",1,ITEM_HP_PLUS_C}, /* ITEM_HP_PLUS_C */
    {"B61",1,ITEM_FP_PLUS_C}, /* ITEM_FP_PLUS_C */
    {"B62",1,ITEM_HAPPY_HEART_B}, /* ITEM_HAPPY_HEART_B */
    {"B63",1,ITEM_POWER_QUAKE}, /* ITEM_POWER_QUAKE */
    {"B64",1,ITEM_FIRE_SHIELD}, /* ITEM_FIRE_SHIELD */
    {"B65",1,ITEM_DIZZY_STOMP}, /* ITEM_DIZZY_STOMP */
    {"B66",1,ITEM_MEGA_QUAKE}, /* ITEM_MEGA_QUAKE */
    {"B67",1,ITEM_S_SMASH_CHG}, /* ITEM_S_SMASH_CHG */
    {"B68",1,ITEM_DAMAGE_DODGE_A}, /* ITEM_DAMAGE_DODGE_A */
    {"B69",1,ITEM_FLOWER_SAVER_B}, /* ITEM_FLOWER_SAVER_B */
    {"B70",1,ITEM_HAPPY_FLOWER_B}, /* ITEM_HAPPY_FLOWER_B */
    {"B71",1,ITEM_MEGA_SMASH}, /* ITEM_MEGA_SMASH */
    {"B72",1,ITEM_S_JUMP_CHG}, /* ITEM_S_JUMP_CHG */
    {"B73",1,ITEM_BUMP_ATTACK}, /* ITEM_BUMP_ATTACK */
    {"B74",1,ITEM_ATTACK_FX_E}, /* ITEM_ATTACK_FX_E */
    {"B75",1,ITEM_LUCKY_DAY}, /* ITEM_LUCKY_DAY */
    {"B76",1,ITEM_MEGA_JUMP}, /* ITEM_MEGA_JUMP */
    {"B77",1,ITEM_P_DOWN_D_UP}, /* ITEM_P_DOWN_D_UP */
    {"B78",1,ITEM_P_UP_D_DOWN}, /* ITEM_P_UP_D_DOWN */
    {"B79",1,ITEM_TRIPLE_DIP}, /* ITEM_TRIPLE_DIP */
    {"B80",1,ITEM_DEEP_FOCUS_C}, /* ITEM_DEEP_FOCUS_C */
    {"S1",0,EVT_INDEX_OF_GAME_FLAG(GF_KMR05_Item_StarPiece)}, /* GF_KMR05_Item_StarPiece */
    {"S3",0,EVT_INDEX_OF_GAME_FLAG(GF_KMR11_Tree1_StarPiece)}, /* GF_KMR11_Tree1_StarPiece */
    {"S4",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC01_Tree1_StarPiece)}, /* GF_MAC01_Tree1_StarPiece */
    {"S5",0,EVT_INDEX_OF_GAME_FLAG(GF_HOS01_Item_StarPiece)}, /* GF_HOS01_Item_StarPiece */
    {"S6",2,1}, /* GB_CompletedQuizzes */
    {"S7",0,EVT_INDEX_OF_GAME_FLAG(GF_NOK12_Item_StarPiece)}, /* GF_NOK12_Item_StarPiece */
    {"S8",0,EVT_INDEX_OF_GAME_FLAG(GF_NOK02_Item_StarPiece)}, /* GF_NOK02_Item_StarPiece */
    {"S9",0,EVT_INDEX_OF_GAME_FLAG(GF_NOK15_Tree1_StarPiece)}, /* GF_NOK15_Tree1_StarPiece */
    {"S10",2,2}, /* GB_CompletedQuizzes */
    {"S11",2,3}, /* GB_CompletedQuizzes */
    {"S12",2,4}, /* GB_CompletedQuizzes */
    {"S13",2,5}, /* GB_CompletedQuizzes */
    {"S14",2,6}, /* GB_CompletedQuizzes */
    {"S15",2,7}, /* GB_CompletedQuizzes */
    {"S16",2,8}, /* GB_CompletedQuizzes */
    {"S17",2,9}, /* GB_CompletedQuizzes */
    {"S18",2,10}, /* GB_CompletedQuizzes */
    {"S19",3,4}, /* GB_KootFavor_Completed+State */
    {"S20",3,4}, /* GB_KootFavor_Completed+State */
    {"S21",3,4}, /* GB_KootFavor_Completed+State */
    {"S22",2,11}, /* GB_CompletedQuizzes */
    {"S23",2,12}, /* GB_CompletedQuizzes */
    {"S24",2,13}, /* GB_CompletedQuizzes */
    {"S25",2,14}, /* GB_CompletedQuizzes */
    {"S26",2,15}, /* GB_CompletedQuizzes */
    {"S27",2,16}, /* GB_CompletedQuizzes */
    {"S28",2,17}, /* GB_CompletedQuizzes */
    {"S29",2,18}, /* GB_CompletedQuizzes */
    {"S30",2,19}, /* GB_CompletedQuizzes */
    {"S31",2,20}, /* GB_CompletedQuizzes */
    {"S32",0,EVT_INDEX_OF_GAME_FLAG(GF_IWA02_Item_StarPiece)}, /* GF_IWA02_Item_StarPiece */
    {"S33",0,EVT_INDEX_OF_GAME_FLAG(GF_IWA03_Item_StarPiece)}, /* GF_IWA03_Item_StarPiece */
    {"S38",0,EVT_INDEX_OF_GAME_FLAG(GF_ISK06_Item_StarPiece)}, /* GF_ISK06_Item_StarPiece */
    {"S39",0,EVT_INDEX_OF_GAME_FLAG(GF_SBK_GaveArtifactToKolorado)}, /* GF_SBK_GaveArtifactToKolorado */
    {"S40",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK07_Item_StarPiece)}, /* GF_TIK07_Item_StarPiece */
    {"S41",3,8}, /* GB_KootFavor_Completed+State */
    {"S42",3,8}, /* GB_KootFavor_Completed+State */
    {"S43",3,8}, /* GB_KootFavor_Completed+State */
    {"S44",2,21}, /* GB_CompletedQuizzes */
    {"S45",2,22}, /* GB_CompletedQuizzes */
    {"S46",2,23}, /* GB_CompletedQuizzes */
    {"S47",2,24}, /* GB_CompletedQuizzes */
    {"S48",2,25}, /* GB_CompletedQuizzes */
    {"S49",2,26}, /* GB_CompletedQuizzes */
    {"S50",2,27}, /* GB_CompletedQuizzes */
    {"S51",2,28}, /* GB_CompletedQuizzes */
    {"S52",2,29}, /* GB_CompletedQuizzes */
    {"S53",2,30}, /* GB_CompletedQuizzes */
    {"S54",0,EVT_INDEX_OF_GAME_FLAG(GF_OBK01_HiddenPanel)}, /* GF_OBK01_HiddenPanel */
    {"S55",0,EVT_INDEX_OF_GAME_FLAG(GF_OBK02_HiddenPanel)}, /* GF_OBK02_HiddenPanel */
    {"S56",0,EVT_INDEX_OF_GAME_FLAG(GF_OBK04_HiddenPanel)}, /* GF_OBK04_HiddenPanel */
    {"S57",0,EVT_INDEX_OF_GAME_FLAG(GF_OBK08_HiddenPanel)}, /* GF_OBK08_HiddenPanel */
    {"S58",0,EVT_INDEX_OF_GAME_FLAG(GF_OBK06_Crate_StarPiece)}, /* GF_OBK06_Crate_StarPiece */
    {"S59",0,EVT_INDEX_OF_GAME_FLAG(GF_KMR00_HiddenPanel)}, /* GF_KMR00_HiddenPanel */
    {"S60",0,EVT_INDEX_OF_GAME_FLAG(GF_KMR03_HiddenPanel)}, /* GF_KMR03_HiddenPanel */
    {"S61",0,EVT_INDEX_OF_GAME_FLAG(GF_KMR11_HiddenPanel)}, /* GF_KMR11_HiddenPanel */
    {"S62",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC00_HiddenPanel)}, /* GF_MAC00_HiddenPanel */
    {"S63",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC02_HiddenPanel)}, /* GF_MAC02_HiddenPanel */
    {"S64",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC03_HiddenPanel)}, /* GF_MAC03_HiddenPanel */
    {"S65",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC05_HiddenPanel)}, /* GF_MAC05_HiddenPanel */
    {"S66",0,EVT_INDEX_OF_GAME_FLAG(GF_HOS00_HiddenPanel)}, /* GF_HOS00_HiddenPanel */
    {"S67",0,EVT_INDEX_OF_GAME_FLAG(GF_HOS01_HiddenPanel)}, /* GF_HOS01_HiddenPanel */
    {"S68",0,EVT_INDEX_OF_GAME_FLAG(GF_HOS06_HiddenPanel)}, /* GF_HOS06_HiddenPanel */
    {"S69",0,EVT_INDEX_OF_GAME_FLAG(GF_NOK13_HiddenPanel)}, /* GF_NOK13_HiddenPanel */
    {"S71",0,EVT_INDEX_OF_GAME_FLAG(GF_NOK01_HiddenPanel)}, /* GF_NOK01_HiddenPanel */
    {"S72",0,EVT_INDEX_OF_GAME_FLAG(GF_IWA01_HiddenPanel)}, /* GF_IWA01_HiddenPanel */
    {"S73",0,EVT_INDEX_OF_GAME_FLAG(GF_SBK33_HiddenPanel)}, /* GF_SBK33_HiddenPanel */
    {"S75",0,EVT_INDEX_OF_GAME_FLAG(GF_MIM12_HiddenPanel)}, /* GF_MIM12_HiddenPanel */
    {"S76",0,EVT_INDEX_OF_GAME_FLAG(GF_ARN04_Item_StarPiece)}, /* GF_ARN04_Item_StarPiece */
    {"S78",0,EVT_INDEX_OF_GAME_FLAG(GF_DGB03_Item_StarPiece)}, /* GF_DGB03_Item_StarPiece */
    {"S79",0,EVT_INDEX_OF_GAME_FLAG(GF_DGB07_Item_StarPiece)}, /* GF_DGB07_Item_StarPiece */
    {"S80",2,31}, /* GB_CompletedQuizzes */
    {"S81",2,32}, /* GB_CompletedQuizzes */
    {"S82",2,33}, /* GB_CompletedQuizzes */
    {"S83",2,34}, /* GB_CompletedQuizzes */
    {"S84",2,35}, /* GB_CompletedQuizzes */
    {"S85",2,36}, /* GB_CompletedQuizzes */
    {"S86",2,37}, /* GB_CompletedQuizzes */
    {"S87",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO04_Item_StarPieceA)}, /* GF_OMO04_Item_StarPieceA */
    {"S88",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO04_Item_StarPieceB)}, /* GF_OMO04_Item_StarPieceB */
    {"S89",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO03_HiddenPanel)}, /* GF_OMO03_HiddenPanel */
    {"S90",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO06_HiddenPanel)}, /* GF_OMO06_HiddenPanel */
    {"S91",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO08_HiddenPanel)}, /* GF_OMO08_HiddenPanel */
    {"S92",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO09_Item_StarPiece)}, /* GF_OMO09_Item_StarPiece */
    {"S93",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO10_HiddenPanel)}, /* GF_OMO10_HiddenPanel */
    {"S94",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC00_DictionaryReturned)}, /* GF_MAC00_DictionaryReturned */
    {"S95",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC01_MailbagReturned)}, /* GF_MAC01_MailbagReturned */
    {"S97",3,12}, /* GB_KootFavor_Completed+State */
    {"S98",3,12}, /* GB_KootFavor_Completed+State */
    {"S99",3,12}, /* GB_KootFavor_Completed+State */
    {"S100",2,38}, /* GB_CompletedQuizzes */
    {"S101",2,39}, /* GB_CompletedQuizzes */
    {"S102",2,40}, /* GB_CompletedQuizzes */
    {"S103",2,41}, /* GB_CompletedQuizzes */
    {"S104",2,42}, /* GB_CompletedQuizzes */
    {"S105",2,43}, /* GB_CompletedQuizzes */
    {"S106",2,44}, /* GB_CompletedQuizzes */
    {"S107",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN01_Tree7_StarPiece)}, /* GF_JAN01_Tree7_StarPiece */
    {"S108",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN02_HiddenPanel)}, /* GF_JAN02_HiddenPanel */
    {"S110",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN15_HiddenPanel)}, /* GF_JAN15_HiddenPanel */
    {"S111",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN04_Item_StarPiece)}, /* GF_JAN04_Item_StarPiece */
    {"S112",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN10_Item_StarPiece)}, /* GF_JAN10_Item_StarPiece */
    {"S114",0,EVT_INDEX_OF_GAME_FLAG(GF_MAC00_Item_StarPiece)}, /* GF_MAC00_Item_StarPiece */
    {"S115",4,1}, /* GB_TIK15_RipCheato_PurchaseCount */
    {"S116",4,5}, /* GB_TIK15_RipCheato_PurchaseCount */
    {"S117",4,10}, /* GB_TIK15_RipCheato_PurchaseCount */
    {"S118",0,EVT_INDEX_OF_GAME_FLAG(GF_KZN09_HiddenPanel)}, /* GF_KZN09_HiddenPanel */
    {"S119",0,EVT_INDEX_OF_GAME_FLAG(GF_KZN18_HiddenPanel)}, /* GF_KZN18_HiddenPanel */
    {"S120",3,16}, /* GB_KootFavor_Completed+State */
    {"S121",3,16}, /* GB_KootFavor_Completed+State */
    {"S122",3,16}, /* GB_KootFavor_Completed+State */
    {"S123",2,45}, /* GB_CompletedQuizzes */
    {"S124",2,46}, /* GB_CompletedQuizzes */
    {"S125",2,47}, /* GB_CompletedQuizzes */
    {"S126",2,48}, /* GB_CompletedQuizzes */
    {"S127",2,49}, /* GB_CompletedQuizzes */
    {"S128",2,50}, /* GB_CompletedQuizzes */
    {"S129",2,51}, /* GB_CompletedQuizzes */
    {"S130",2,52}, /* GB_CompletedQuizzes */
    {"S131",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO14_Item_StarPiece)}, /* GF_FLO14_Item_StarPiece */
    {"S132",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO03_HiddenPanel)}, /* GF_FLO03_HiddenPanel */
    {"S133",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO24_HiddenPanel)}, /* GF_FLO24_HiddenPanel */
    {"S134",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO25_HiddenPanel)}, /* GF_FLO25_HiddenPanel */
    {"S135",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO08_Item_StarPiece)}, /* GF_FLO08_Item_StarPiece */
    {"S136",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO16_Item_StarPiece)}, /* GF_FLO16_Item_StarPiece */
    {"S138",3,20}, /* GB_KootFavor_Completed+State */
    {"S139",3,20}, /* GB_KootFavor_Completed+State */
    {"S140",3,20}, /* GB_KootFavor_Completed+State */
    {"S141",2,53}, /* GB_CompletedQuizzes */
    {"S142",2,54}, /* GB_CompletedQuizzes */
    {"S143",2,55}, /* GB_CompletedQuizzes */
    {"S144",2,56}, /* GB_CompletedQuizzes */
    {"S145",2,57}, /* GB_CompletedQuizzes */
    {"S146",2,58}, /* GB_CompletedQuizzes */
    {"S147",2,59}, /* GB_CompletedQuizzes */
    {"S148",2,60}, /* GB_CompletedQuizzes */
    {"S149",0,EVT_INDEX_OF_GAME_FLAG(GF_SAM01_HiddenPanel)}, /* GF_SAM01_HiddenPanel */
    {"S150",0,EVT_INDEX_OF_GAME_FLAG(GF_SAM04_HiddenPanel)}, /* GF_SAM04_HiddenPanel */
    {"S153",0,EVT_INDEX_OF_GAME_FLAG(GF_SAM10_Item_StarPiece)}, /* GF_SAM10_Item_StarPiece */
    {"S154",0,EVT_INDEX_OF_GAME_FLAG(GF_PRA15_Item_StarPiece)}, /* GF_PRA15_Item_StarPiece */
    {"S155",0,EVT_INDEX_OF_GAME_FLAG(GF_PRA21_HiddenPanel)}, /* GF_PRA21_HiddenPanel */
    {"S156",0,EVT_INDEX_OF_GAME_FLAG(GF_PRA22_HiddenPanel)}, /* GF_PRA22_HiddenPanel */
    {"S157",2,61}, /* GB_CompletedQuizzes */
    {"S158",2,62}, /* GB_CompletedQuizzes */
    {"S159",2,63}, /* GB_CompletedQuizzes */
    {"S160",2,64}, /* GB_CompletedQuizzes */
    {"U1",0,EVT_INDEX_OF_GAME_FLAG(GF_SBK56_SuperBlock)}, /* GF_SBK56_SuperBlock */
    {"U2",0,EVT_INDEX_OF_GAME_FLAG(GF_ISK10_SuperBlock)}, /* GF_ISK10_SuperBlock */
    {"U3",0,EVT_INDEX_OF_GAME_FLAG(GF_IWA10_SuperBlock)}, /* GF_IWA10_SuperBlock */
    {"U4",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK07_SuperBlock)}, /* GF_TIK07_SuperBlock */
    {"U5",0,EVT_INDEX_OF_GAME_FLAG(GF_DGB04_SuperBlock)}, /* GF_DGB04_SuperBlock */
    {"U6",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK10_SuperBlock)}, /* GF_TIK10_SuperBlock */
    {"U7",0,EVT_INDEX_OF_GAME_FLAG(GF_OMO11_SuperBlock)}, /* GF_OMO11_SuperBlock */
    {"U8",0,EVT_INDEX_OF_GAME_FLAG(GF_JAN08_SuperBlock)}, /* GF_JAN08_SuperBlock */
    {"U9",0,EVT_INDEX_OF_GAME_FLAG(GF_KZN04_SuperBlock)}, /* GF_KZN04_SuperBlock */
    {"U10",0,EVT_INDEX_OF_GAME_FLAG(GF_KZN09_SuperBlock)}, /* GF_KZN09_SuperBlock */
    {"U11",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK19_SuperBlock)}, /* GF_TIK19_SuperBlock */
    {"U12",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK02_SuperBlock)}, /* GF_TIK02_SuperBlock */
    {"U13",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO08_SuperBlock)}, /* GF_FLO08_SuperBlock */
    {"U14",0,EVT_INDEX_OF_GAME_FLAG(GF_FLO16_SuperBlock)}, /* GF_FLO16_SuperBlock */
    {"U15",0,EVT_INDEX_OF_GAME_FLAG(GF_TIK17_SuperBlock)}, /* GF_TIK17_SuperBlock */
    {"U16",0,EVT_INDEX_OF_GAME_FLAG(GF_SAM08_SuperBlock)}, /* GF_SAM08_SuperBlock */
 };
int pm_guide_supported(const char *id) {
 if(!id)return 0;
 for(unsigned i=0;i<sizeof rules/sizeof rules[0];i++)if(id_equal(id,rules[i].id))return 1;
 return 0;
}
int pm_guide_query(void *ctx,const char *id) {
 const PmGuideSource *s=(const PmGuideSource *)ctx; if (!s || !s->read || !id) return -1;
 for (unsigned i=0;i<sizeof rules/sizeof rules[0];i++) {
  if (id_equal(id,rules[i].id)) {
   if(rules[i].kind==PM_GUIDE_DELIVERY) {
    int found=s->read(s->ctx,PM_GUIDE_FLAG,rules[i].value), held, joined=1;
    if(found!=0 && found!=1)return -1;
    if(!found)return 0;
    if(rules[i].parakarry) joined=s->read(s->ctx,PM_GUIDE_STORY,STORY_CH2_PARAKARRY_JOINED_PARTY);
    if(joined!=0 && joined!=1)return -1;
    if(!joined)return 0;
    held=s->read(s->ctx,PM_GUIDE_KEY,rules[i].item);
    return held==0?1:held==1?0:-1;
   }
   if(rules[i].kind==PM_GUIDE_PEACH_BADGE) {
    int has=s->read(s->ctx,PM_GUIDE_BADGE,rules[i].value), retrieved, chapter;
    if(has!=0 && has!=1)return -1;
    if(!has)return 0;
    retrieved=s->read(s->ctx,PM_GUIDE_FLAG,EVT_INDEX_OF_GAME_FLAG(GF_KKJ_Retrieved_DeepFocus));
    if(retrieved!=0 && retrieved!=1)return -1;
    if(retrieved)return 1;
    chapter=s->read(s->ctx,PM_GUIDE_STORY,STORY_CH8_REACHED_PEACHS_CASTLE);
    return chapter==0 || chapter==1 ? chapter : -1;
   }
   int v=s->read(s->ctx,rules[i].kind,rules[i].value);
   return v==0 || v==1 ? v : -1;
  }
 }
 return -1;
}
