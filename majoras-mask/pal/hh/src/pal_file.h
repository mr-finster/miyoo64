extern int port_pal_language(void);
static TexturePtr pal_file(TexturePtr original) {
    static const u32 files[][4] = {
        {0x1014050, 0x1013c50, 0x1013850, 0x1014450}, /* gFileSelAreYouSureCopyENGTex */
        {0x101a050, 0x1019c50, 0x1019850, 0x101a450}, /* gFileSelAreYouSureEraseENGTex */
        {0x1022ed0, 0x10226d0, 0x1021ed0, 0x10236d0}, /* gFileSelCopyButtonENGTex */
        {0x1015050, 0x1014c50, 0x1014850, 0x1015450}, /* gFileSelCopyToWhichFileENGTex */
        {0x1013050, 0x1012c50, 0x1012850, 0x1013450}, /* gFileSelCopyWhichFileENGTex */
        {0x1006e00, 0x1006500, 0x1005c00, 0x1007700}, /* gFileSelDecideCancelENGTex */
        {0x1004900, 0x1003f80, 0x1003600, 0x1005280}, /* gFileSelDecideSaveENGTex */
        {0x10460d0, 0x102e450, 0x102ded0, 0x102ef50}, /* gFileSelENDButtonENGTex */
        {0x102ced0, 0x102c6d0, 0x102bed0, 0x102d6d0}, /* gFileSelEraseButtonENGTex */
        {0x1019050, 0x1018c50, 0x1018850, 0x1019450}, /* gFileSelEraseWhichFileENGTex */
        {0x1024ed0, 0x10246d0, 0x1023ed0, 0x10256d0}, /* gFileSelFile1ButtonENGTex */
        {0x1026ed0, 0x10266d0, 0x1025ed0, 0x10276d0}, /* gFileSelFile2ButtonENGTex */
        {0x1028ed0, 0x10286d0, 0x1027ed0, 0x10296d0}, /* gFileSelFile3ButtonENGTex */
        {0x1016050, 0x1015c50, 0x1015850, 0x1016450}, /* gFileSelFileCopiedENGTex */
        {0x1011050, 0x1010c50, 0x1010850, 0x1011450}, /* gFileSelFileEmptyENGTex */
        {0x101b050, 0x101ac50, 0x101a850, 0x101b450}, /* gFileSelFileErasedENGTex */
        {0x1012050, 0x1011c50, 0x1011850, 0x1012450}, /* gFileSelFileInUseENGTex */
        {0x104dfd0, 0x104e450, 0x104e210, 0x104e690}, /* gFileSelFinalDayENGTex */
        {0x104e8d0, 0x104ed50, 0x104eb10, 0x104ef90}, /* gFileSelFirstDayENGTex */
        {0x104fad0, 0x104fcd0, 0x104fed0, 0x10500d0}, /* gFileSelMASKSENGTex */
        {0x1002f00, 0x1002b80, 0x1002800, 0x1003280}, /* gFileSelNameENGTex */
        {0x1010050, 0x100fc50, 0x100f850, 0x1010450}, /* gFileSelNoEmptyFileENGTex */
        {0x100e050, 0x100dc50, 0x100d850, 0x100e450}, /* gFileSelNoFileToCopyENGTex */
        {0x100f050, 0x100ec50, 0x100e850, 0x100f450}, /* gFileSelNoFileToEraseENGTex */
        {0x1017050, 0x1016c50, 0x1016850, 0x1017450}, /* gFileSelOpenThisFileENGTex */
        {0x10304d0, 0x102fcd0, 0x102f4d0, 0x1030cd0}, /* gFileSelOptionsButtonENGTex */
        {0x1018050, 0x1017c50, 0x1017850, 0x1018450}, /* gFileSelPleaseSelectAFileENGTex */
        {0x1009200, 0x1008900, 0x1008000, 0x1009b00}, /* gFileSelPleaseWaitENGTex */
        {0x10324d0, 0x1031cd0, 0x10314d0, 0x1032cd0}, /* gFileSelQuitButtonENGTex */
        {0x104f1d0, 0x104f650, 0x104f410, 0x104f890}, /* gFileSelSecondDayENGTex */
        {0x102aed0, 0x102a6d0, 0x1029ed0, 0x102b6d0}, /* gFileSelYesButtonENGTex */
    };
    for (unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++)
        if ((u32)original==files[i][0]) return (TexturePtr)files[i][port_pal_language()];
    return original;
}
