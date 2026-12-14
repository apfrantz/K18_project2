//isam_file.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "isam_file.h"

/* Πίνακας ανοιχτών αρχείων ευρετηρίου, κρατάει pinned το block 0 και την κατάσταση του iterator */
static ISAM_info OpenFiles[BF_MAX_OPEN_FILES];

/* Κωδικός τελευταίου σφάλματος για την ISAM_PrintError */
static ISAM_ErrorCode LastError = ISAM_OK;

/* Βοηθητικό macro: καλεί μια συνάρτηση του επιπέδου BF και, σε περίπτωση
   σφάλματος, εκτυπώνει την περιγραφή του και επιστρέφει ISAM_ERROR */
#define CALL_BF(call)            \
{                                \
    BF_ErrorCode code = call;    \
    if (code != BF_OK) {         \
        BF_PrintError(code);     \
        LastError = ISAM_ERROR;  \
        return ISAM_ERROR;       \
    }                            \
}

ISAM_ErrorCode ISAM_CreateIndex(const char *fileName, const char *attrName, const int attrLen) {
    if (fileName == NULL || attrName == NULL || attrLen <= 0) {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    int file_desc;
    BF_ErrorCode file_code;

    // το όνομα του ευρετηρίου είναι fileName-attrName.isam
    char indexName[100];
    int len = snprintf(indexName, sizeof(indexName), "%s-%s.isam", fileName, attrName);
    if (len < 0 || len >= (int)sizeof(indexName)) {
        fprintf(stderr, "Index file name is too long\n");
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    /* Δημιουργία νέου αρχείου BF, αποτυγχάνει αν υπάρχει ήδη */
    CALL_BF(BF_CreateFile(indexName));
    CALL_BF(BF_OpenFile(indexName, &file_desc));

    BF_Block *block;
    BF_Block_Init(&block);

    /* Δέσμευση block 0 για τα μεταδεδομένα */
    file_code = BF_AllocateBlock(file_desc, block);
    if (file_code != BF_OK) {
        BF_PrintError(file_code);
        BF_Block_Destroy(&block);
        BF_CloseFile(file_desc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    char *data = BF_Block_GetData(block);

    // Το block 0 κρατάει "ISAMFILE" και στη συνέχεια τη δομή των μεταδεδομένων
    memset(data, 0, BF_BLOCK_SIZE);
    memcpy(data, "ISAMFILE", 8);

    ISAM_metadata *meta = (ISAM_metadata *)(data + 8);
    strncpy(meta->attrName, attrName, sizeof(meta->attrName) - 1);
    meta->attrLen = attrLen;
    // τα last_block_id, is_sorted, dir_first_block, dir_blocks είναι 0 από το memset

    BF_Block_SetDirty(block);

    file_code = BF_UnpinBlock(block);
    if(file_code != BF_OK)
    {
        BF_PrintError(file_code);
        BF_Block_Destroy(&block);
        BF_CloseFile(file_desc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    BF_Block_Destroy(&block);
    CALL_BF(BF_CloseFile(file_desc));

    return ISAM_OK;
}

ISAM_ErrorCode ISAM_DestroyIndex(const char *IndexFileName){
    if(IndexFileName == NULL)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    // αν το αρχείο είναι ανοιχτό στον πίνακα OpenFiles δεν μπορεί να διαγραφεί
    for(int i = 0; i < BF_MAX_OPEN_FILES; i++)
    {
        if(OpenFiles[i].headerBlock != NULL && strcmp(OpenFiles[i].fileName, IndexFileName) == 0)
        {
            fprintf(stderr, "%s is open and cannot be destroyed\n", IndexFileName);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
    }

    // διαγραφή από το σύστημα αρχείων
    if(remove(IndexFileName) != 0)
    {
        perror(IndexFileName);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    return ISAM_OK;
}

ISAM_ErrorCode ISAM_OpenIndexFile(const char *IndexFileName, int *IndexFileDesc){
    if(IndexFileDesc == NULL || IndexFileName == NULL)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    CALL_BF(BF_OpenFile(IndexFileName, IndexFileDesc));
    if(*IndexFileDesc < 0 || *IndexFileDesc > BF_MAX_OPEN_FILES - 1 || OpenFiles[*IndexFileDesc].headerBlock != NULL)
    {
        BF_CloseFile(*IndexFileDesc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    /* το block 0 γίνεται pin και μένει στη μνήμη μέχρι το ISAM_CloseIndexFile */
    BF_Block *Block0;
    BF_Block_Init(&Block0);
    BF_ErrorCode GetCode = BF_GetBlock(*IndexFileDesc, 0, Block0);
    if(GetCode != BF_OK)
    {
        BF_PrintError(GetCode);
        BF_Block_Destroy(&Block0);
        BF_CloseFile(*IndexFileDesc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    /* έλεγχος εγκυρότητας αρχειου ISAM μέσω της υπογραφής "ISAMFILE" */
    char *Data = BF_Block_GetData(Block0);
    if(memcmp(Data, "ISAMFILE", 8) != 0)
    {
        fprintf(stderr, "%s is not an ISAM file\n", IndexFileName);
        BF_UnpinBlock(Block0);
        BF_Block_Destroy(&Block0);
        BF_CloseFile(*IndexFileDesc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    ISAM_info *info = &OpenFiles[*IndexFileDesc];
    info -> fileDesc = *IndexFileDesc;
    info -> headerBlock = Block0;
    strncpy(info -> fileName, IndexFileName, sizeof(info -> fileName) - 1);
    info -> iterator_active = 0;

    ISAM_metadata *meta = (ISAM_metadata*)(Data + 8);
    if(!strcmp(meta -> attrName, "id") || !strcmp(meta -> attrName, "postcode"))
    {
        info -> attrType = 0;
    }
    else
    {
        info -> attrType = 1;
    }
    /* Κάθε μπλοκ έχει 4 bytes header με το πλήθος των εγγραφών και στη συνέχεια βρίσκονται τα ζεύγη [key, blockID] */
    info -> entry_size = meta -> attrLen + sizeof(int);
    info -> max_entries = (BF_BLOCK_SIZE - sizeof(int)) / info -> entry_size;
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_CloseIndexFile(int IndexFileDesc){
    if(IndexFileDesc < 0 || IndexFileDesc > BF_MAX_OPEN_FILES - 1 || OpenFiles[IndexFileDesc].headerBlock == NULL)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    /* Γίνεται unpin και αποδέσμευση του block 0 */
    BF_Block *Block0 = OpenFiles[IndexFileDesc].headerBlock;
    BF_ErrorCode UnpinCode = BF_UnpinBlock(Block0);
    if(UnpinCode != BF_OK)
    {
        BF_Block_Destroy(&Block0);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    BF_Block_Destroy(&Block0);
    CALL_BF(BF_CloseFile(IndexFileDesc));
    memset(&OpenFiles[IndexFileDesc], 0, sizeof(ISAM_info));
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_InsertEntry(int IndexFileDesc, void *entryValue, void *entryBlockID){
    if(IndexFileDesc < 0 || IndexFileDesc > BF_MAX_OPEN_FILES - 1 || OpenFiles[IndexFileDesc].headerBlock == NULL || entryValue == NULL || entryBlockID == NULL)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    ISAM_info *info = &OpenFiles[IndexFileDesc];
    char *Data = BF_Block_GetData(info -> headerBlock);
    ISAM_metadata *meta = (ISAM_metadata*)(Data + 8);
    /* Αν έχει γίνει ταξινόμηση του ευρετηρίου τότε δεν μπορεί να γίνει η εισαγωγή */
    if(meta -> is_sorted == 1)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    char *BlockData;
    BF_Block *Block;
    BF_Block_Init(&Block);
    BF_ErrorCode ErrorCode;
    if(meta -> last_block_id == 0)
    {
        /* Δέσμευση του block 1 */
        ErrorCode = BF_AllocateBlock(IndexFileDesc, Block);
        if(ErrorCode != BF_OK)
        {
            BF_Block_Destroy(&Block);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
        BlockData = BF_Block_GetData(Block);
        meta -> last_block_id = 1;
        BF_Block_SetDirty(info -> headerBlock);
        *(int*)BlockData = 1;
    }
    else
    {
        /* Προσπέλαση του τελευταίου block του 1ου επιπέδου */
        ErrorCode = BF_GetBlock(IndexFileDesc, meta -> last_block_id, Block);
        if(ErrorCode != BF_OK)
        {
            BF_Block_Destroy(&Block);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
        BlockData = BF_Block_GetData(Block);
        /* Αν το τελευταίο block γέμισε, γίνεται unpin και δέσμευση του νέου block */
        if(*(int*)BlockData == info -> max_entries)
        {
            ErrorCode = BF_UnpinBlock(Block);
            if(ErrorCode != BF_OK)
            {
                BF_Block_Destroy(&Block);
                LastError = ISAM_ERROR;
                return ISAM_ERROR;
            }
            ErrorCode = BF_AllocateBlock(IndexFileDesc, Block);
            if(ErrorCode != BF_OK)
            {
                BF_Block_Destroy(&Block);
                LastError = ISAM_ERROR;
                return ISAM_ERROR;
            }
            meta -> last_block_id++;
            BF_Block_SetDirty(info -> headerBlock);
            BlockData = BF_Block_GetData(Block);
            *(int*)BlockData = 1;
        }
        else
        {
            (*(int*)BlockData)++;
        }
    }
    /* Εγγραφή ζεύγους [key, blockID] στη νέα θέση */
    int slot = (*(int*)BlockData) - 1;
    char *KeyDestination = BlockData + sizeof(int) + info -> entry_size * slot;
    if(info -> attrType == 0)
    {
        memcpy(KeyDestination, entryValue, sizeof(int));
    }
    else
    {
        memset(KeyDestination, 0, meta -> attrLen);
        strncpy(KeyDestination, (const char*)entryValue, meta -> attrLen);
    }
    memcpy(BlockData + sizeof(int) + info -> entry_size * slot + meta -> attrLen, entryBlockID, sizeof(int));
    BF_Block_SetDirty(Block);
    ErrorCode = BF_UnpinBlock(Block);
    if(ErrorCode != BF_OK)
    {
        BF_Block_Destroy(&Block);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    BF_Block_Destroy(&Block);
    return ISAM_OK;
}

/* Δομή για την παρακολούθηση κάθε ενεργού run στο K-way merge */
typedef struct RunCursor {
    int CurrentBlock;      // Τρέχον block του run στο προσωρινό αρχείο
    int EndBlock;          // Όριο τέλους του run
    int CurrentSlot;       // Τρέχουσα καταχώρηση μέσα στο Current Block
    int NumberofEntries;   // Σύνολο καταχωρήσεων του Current block
    char *Data;            // Δείκτης στα δεδομένα του pinned buffer
} RunCursor;

static int CompareEntries(const char *a, const char *b, int attrType, int attrLen){
    if(attrType == 0)
    {
        int intA = *(const int*)a;
        int intB = *(const int*)b;
        return (intA > intB) - (intA < intB);
    }
    else
    {
        return strncmp(a, b, attrLen);
    }
}

static void SwapEntries(char *a, char *b, int entrySize){
    char temp[30]; /* Το μεγαλύτερο entry size είναι 25 (firstname) + 4 (int) = 29 bytes */
    memcpy(temp, a, entrySize);
    memcpy(a, b, entrySize);
    memcpy(b, temp, entrySize);
}

/* Μετατρέπει έναν ενιαίο σειριακό δείκτη index σε δείκτη μνήμης πάνω στα pinned blocks,
   ώστε η ταξινόμηση να γίνεται απευθείας στα buffers χωρίς βοηθητικούς πίνακες */
static char *GetPinnedEntry(char **BlockPointers, int maxEntries, int EntrySize, int index){
    int b = index / maxEntries;
    int slot = index % maxEntries;
    return BlockPointers[b] + sizeof(int) + slot * EntrySize;
}

/* In place Insertion Sort απευθείας πάνω στα δεδομένα των pinned blocks */
static void SortPinnedBlocks(char **BlockPointers, int TotalEntries, int MaxEntries, int EntrySize, int AttrType, int AttrLen){
    for(int i = 1; i < TotalEntries; i++)
    {
        for(int j = i; j > 0; j--)
        {
            char *Previous = GetPinnedEntry(BlockPointers, MaxEntries, EntrySize, j - 1);
            char *Current = GetPinnedEntry(BlockPointers, MaxEntries, EntrySize, j);
            if(CompareEntries(Previous, Current, AttrType, AttrLen) > 0)
            {
                SwapEntries(Previous, Current, EntrySize);
            }
            else
            {
                break;
            }
        }
    }
}

/* Αποδέσμευση των pinned buffers, δομών BF_Block και προσωρινών αρχείων */
static ISAM_ErrorCode Cleanup(BF_Block **Buffers, int *Pinned, int TempFileDesc[2], char TempName[2][64], BF_ErrorCode Error){
    if(Error != BF_OK)
    {
        BF_PrintError(Error);
    }
    for(int i = 0; i < ISAM_BUFFERS_FOR_SORTING; i++)
    {
        if(Pinned[i])
        {
            BF_UnpinBlock(Buffers[i]);
        }
        BF_Block_Destroy(&Buffers[i]);
    }
    for(int i = 0; i < 2; i++)
    {
        if(TempFileDesc[i] != -1)
        {
            BF_CloseFile(TempFileDesc[i]);
            remove(TempName[i]);
        }
    }
    if(Error != BF_OK)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_SortAscending(int IndexFileDesc){
    if(IndexFileDesc < 0 || IndexFileDesc > BF_MAX_OPEN_FILES - 1 || OpenFiles[IndexFileDesc].headerBlock == NULL || ISAM_BUFFERS_FOR_SORTING < 3)
    {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    ISAM_info *info = &OpenFiles[IndexFileDesc];
    char *Data = BF_Block_GetData(info -> headerBlock);
    ISAM_metadata *meta = (ISAM_metadata*)(Data + 8);
    /* Αν είναι ήδη ταξινομημένο, δεν γίνεται τίποτα */
    if(meta -> is_sorted == 1)
    {
        return ISAM_OK;
    }
    /* Αν το ευρετήριο είναι άδειο, το μαρκάρουμε ως ταξινομημένο χωρίς 2ο επίπεδο */
    if(meta -> last_block_id == 0)
    {
        meta -> is_sorted = 1;
        meta -> dir_blocks = 0;
        meta -> dir_first_block = 0;
        info -> iterator_active = 0;
        BF_Block_SetDirty(info -> headerBlock);
        return ISAM_OK;
    }
    BF_Block *Buffers[ISAM_BUFFERS_FOR_SORTING];
    int Pinned[ISAM_BUFFERS_FOR_SORTING];
    for(int i = 0; i < ISAM_BUFFERS_FOR_SORTING; i++)
    {
        BF_Block_Init(&Buffers[i]);
        Pinned[i] = 0;
    }
    BF_ErrorCode Error;
    char TempName[2][64];
    int TempFileDesc[2] = {-1, -1};
    snprintf(TempName[0], sizeof(TempName[0]), "Temp_Sort0_%d.bf", IndexFileDesc);
    snprintf(TempName[1], sizeof(TempName[1]), "Temp_Sort1_%d.bf", IndexFileDesc);
    int TotalBlocks = meta -> last_block_id;
    char *BlockPointers[ISAM_BUFFERS_FOR_SORTING] = {0};
    /* Αν όλα τα blocks χωράνε ταυτόχρονα στους διαθέσιμους buffers, γίνεται κατευθείαν in place ταξινόμηση */
    if(TotalBlocks <= ISAM_BUFFERS_FOR_SORTING)
    {
        for(int i = 0; i < TotalBlocks; i++)
        {
            Error = BF_GetBlock(IndexFileDesc, i + 1, Buffers[i]);
            if(Error != BF_OK)
            {
                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
            }
            Pinned[i] = 1;
            BlockPointers[i] = BF_Block_GetData(Buffers[i]);
        }
        int TotalEntries = (TotalBlocks - 1) * info -> max_entries + (*(int*)BlockPointers[TotalBlocks - 1]);
        SortPinnedBlocks(BlockPointers, TotalEntries, info -> max_entries, info -> entry_size, info -> attrType, meta -> attrLen);
        for(int i = 0; i < TotalBlocks; i++)
        {
            BF_Block_SetDirty(Buffers[i]);
            Error = BF_UnpinBlock(Buffers[i]);
            Pinned[i] = 0;
            if(Error != BF_OK)
            {
                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
            }
        }
    }
    /* External Merge Sort */
    else
    {
        /* σε περίπτωση που υπάρχει και άλλο αρχείο με
        το ίδιο όνομα, το καθαρίζουμε πρωτού γράψουμε */
        remove(TempName[0]);
        Error = BF_CreateFile(TempName[0]);
        if(Error != BF_OK)
        {
            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
        }
        Error = BF_OpenFile(TempName[0], &TempFileDesc[0]);
        if(Error != BF_OK)
        {
            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
        }
        /* Pass 0: Διαβάζουμε ανά ISAM_BUFFERS_FOR_SORTING blocks, ταξινομούμε τη μνήμη και γράφουμε αρχικά runs στο Temp_Sort0 */
        char BlockCopy[BF_BLOCK_SIZE];
        for(int StartBlock = 1; StartBlock <= TotalBlocks; StartBlock += ISAM_BUFFERS_FOR_SORTING)
        {
            int Count = TotalBlocks - StartBlock + 1;
            if(Count > ISAM_BUFFERS_FOR_SORTING)
            {
                Count = ISAM_BUFFERS_FOR_SORTING;
            }
            for(int i = 0; i < Count; i++)
            {
                Error = BF_GetBlock(IndexFileDesc, StartBlock + i, Buffers[i]);
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
                Pinned[i] = 1;
                BlockPointers[i] = BF_Block_GetData(Buffers[i]);
            }
            int EntriesforSorting = (Count - 1) * info -> max_entries + (*(int*)BlockPointers[Count - 1]);
            SortPinnedBlocks(BlockPointers, EntriesforSorting, info -> max_entries, info -> entry_size, info -> attrType, meta -> attrLen);
            for(int i = 0; i < Count; i++)
            {
                memcpy(BlockCopy, BlockPointers[i], BF_BLOCK_SIZE);
                Error = BF_UnpinBlock(Buffers[i]);
                Pinned[i] = 0;
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
                Error = BF_AllocateBlock(TempFileDesc[0], Buffers[i]);
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
                Pinned[i] = 1;
                memcpy(BF_Block_GetData(Buffers[i]), BlockCopy, BF_BLOCK_SIZE);
                BF_Block_SetDirty(Buffers[i]);
                Error = BF_UnpinBlock(Buffers[i]);
                Pinned[i] = 0;
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
            }
        }
        /* Περάσματα συγχώνευσης: K input buffers + 1 output buffer (Buffers[K]) */
        int K = ISAM_BUFFERS_FOR_SORTING - 1;
        int RunSize = ISAM_BUFFERS_FOR_SORTING;
        int SourceIndex = 0;
        RunCursor Runs[K];
        /* Κάθε επανάληψη εκτελεί ένα πέρασμα συγχώνευσης ομάδων των K runs,
           πολλαπλασιάζοντας το μέγεθος κάθε run με K, μέχρι να απομείνει 1 ενιαίο ταξινομημένο run */
        while(RunSize < TotalBlocks)
        {
            int DestinationIndex = 1 - SourceIndex;
            /* Στο τελικό πέρασμα γράφουμε απευθείας πίσω στα blocks 1..Total Blocks */
            int IsFinalPass = RunSize * K < TotalBlocks ? 0: 1;
            if(IsFinalPass == 0)
            {
                remove(TempName[DestinationIndex]);
                Error = BF_CreateFile(TempName[DestinationIndex]);
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
                Error = BF_OpenFile(TempName[DestinationIndex], &TempFileDesc[DestinationIndex]);
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
            }
            int OutputBlockID = 0, OutputSlot = 0;
            char *OutputData = NULL;
            /* Συγχώνευση κάθε ομάδας έως K διαδοχικών runs */
            for(int GroupStart = 0; GroupStart < TotalBlocks; GroupStart += K * RunSize)
            {
                int ActiveRuns = 0;
                for(int i = 0; i < K; i++)
                {
                    int Start = GroupStart + i * RunSize;
                    if(Start >= TotalBlocks)
                    {
                        break;
                    }
                    Runs[i].CurrentBlock = Start;
                    Runs[i].EndBlock = (Start + RunSize > TotalBlocks)? TotalBlocks: Start + RunSize;
                    Runs[i].CurrentSlot = 0;
                    ActiveRuns++;
                }
                /* Κάνουμε pin το πρώτο block κάθε ενεργού run */
                for(int i = 0; i < ActiveRuns; i++)
                {
                    Error = BF_GetBlock(TempFileDesc[SourceIndex], Runs[i].CurrentBlock, Buffers[i]);
                    if(Error != BF_OK)
                    {
                        return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                    }
                    Pinned[i] = 1;
                    Runs[i].Data = BF_Block_GetData(Buffers[i]);
                    Runs[i].NumberofEntries = *(int*)Runs[i].Data;
                }
                /* Επιλογή της μικρότερης τρέχουσας εγγραφής από τα K runs και εγγραφή στο output buffer */
                while(1)
                {
                    int BestRun = -1;
                    char *BestKey = NULL;
                    for(int i = 0; i < ActiveRuns; i++)
                    {
                        if(Runs[i].CurrentSlot < Runs[i].NumberofEntries)
                        {
                            char *CandidateKey = Runs[i].Data + 4 + Runs[i].CurrentSlot * info -> entry_size;
                            if(BestRun == -1 || CompareEntries(CandidateKey, BestKey, info -> attrType, meta -> attrLen) < 0)
                            {
                                BestRun = i;
                                BestKey = CandidateKey;
                            }
                        }
                    }
                    /* αν εξαντλήθηκαν όλα τα runs της ομάδας */
                    if(BestRun == -1)
                    {
                        break;
                    }
                    /* αν χρειαστεί νέο output block */
                    if(OutputSlot == 0)
                    {
                        if(IsFinalPass == 1)
                        {
                            Error = BF_GetBlock(IndexFileDesc, OutputBlockID + 1, Buffers[K]);
                        }
                        else
                        {
                            Error = BF_AllocateBlock(TempFileDesc[DestinationIndex], Buffers[K]);
                        }
                        if(Error != BF_OK)
                        {
                            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                        }
                        Pinned[K] = 1;
                        OutputData = BF_Block_GetData(Buffers[K]);
                    }
                    /* αντιγραφή της μικρότερης εγγραφής στο Output block */
                    char *DestinationEntry = OutputData + 4 + OutputSlot *info -> entry_size;
                    memcpy(DestinationEntry, BestKey, info -> entry_size);
                    OutputSlot++;
                    /* Αν γέμισε το output block, το κάνουμε dirty και unpin */
                    if(OutputSlot == info -> max_entries)
                    {
                        *(int*)OutputData = OutputSlot;
                        BF_Block_SetDirty(Buffers[K]);
                        Error = BF_UnpinBlock(Buffers[K]);
                        Pinned[K] = 0;
                        if(Error != BF_OK)
                        {
                            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                        }
                        OutputBlockID++;
                        OutputSlot = 0;
                    }
                    /* προχωράμε τον δείκτη στο run από όπου πήραμε την εγγραφή */
                    Runs[BestRun].CurrentSlot++;
                    if(Runs[BestRun].CurrentSlot == Runs[BestRun].NumberofEntries)
                    {
                        Error = BF_UnpinBlock(Buffers[BestRun]);
                        Pinned[BestRun] = 0;
                        if(Error != BF_OK)
                        {
                            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                        }
                        Runs[BestRun].CurrentBlock++;
                        if(Runs[BestRun].CurrentBlock < Runs[BestRun].EndBlock)
                        {
                            Error = BF_GetBlock(TempFileDesc[SourceIndex], Runs[BestRun].CurrentBlock, Buffers[BestRun]);
                            if(Error != BF_OK)
                            {
                                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                            }
                            Pinned[BestRun] = 1;
                            Runs[BestRun].Data = BF_Block_GetData(Buffers[BestRun]);
                            Runs[BestRun].NumberofEntries = *(int*)Runs[BestRun].Data;
                            Runs[BestRun].CurrentSlot = 0;
                        }
                    }
                }
            }
            /* αν έμεινε μισογεμάτο το output block, γράφουμε τον τελικό μετρητή εγγραφών
               στην αρχή του block, το σημαδεύουμε ως dirty και το κάνουμε unpin */
            if(OutputSlot > 0)
            {
                *(int*)OutputData = OutputSlot;
                BF_Block_SetDirty(Buffers[K]);
                Error = BF_UnpinBlock(Buffers[K]);
                Pinned[K] = 0;
                if(Error != BF_OK)
                {
                    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
                }
            }
            /* Κλείσιμο και διαγραφή του προσωρινού αρχείου εισόδου του περάσματος */
            Error = BF_CloseFile(TempFileDesc[SourceIndex]);
            if(Error != BF_OK)
            {
                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
            }
            remove(TempName[SourceIndex]);
            TempFileDesc[SourceIndex] = -1;
            RunSize *= K;
            if(IsFinalPass == 0)
            {
                SourceIndex = DestinationIndex;
            }
        }
    }
    /* Κατασκευή 2ου επιπέδου στο τέλος του αρχείου και Αποθήκευση ως [1ο κλειδί του block,
       BlockID] για κάθε block του ταξινομημένου 1ου επιπέδου*/
    int DirBlocksCount = 0, DirSlot = 0;
    char *DirData = NULL;
    /* Σάρωση 1ου επιπέδου στο buffers[0] και κατασκευή 2ου επιπέδου στο buffers[1] */
    for(int BlockID = 1; BlockID <= TotalBlocks; BlockID++)
    {
        Error = BF_GetBlock(IndexFileDesc, BlockID, Buffers[0]);
        if(Error != BF_OK)
        {
            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
        }
        Pinned[0] = 1;
        char *Level1Data = BF_Block_GetData(Buffers[0]);
        /* Δέσμευση νέου directory block στο τέλος του αρχείου όταν χρειάζεται */
        if(DirSlot == 0)
        {
            Error = BF_AllocateBlock(IndexFileDesc, Buffers[1]);
            if(Error != BF_OK)
            {
                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
            }
            Pinned[1] = 1;
            DirData = BF_Block_GetData(Buffers[1]);
            DirBlocksCount++;
        }
        /* Εγγραφή [1ο κλειδί του block, BlockID] στο directory μετά τα 4 Bytes του header*/
        char *DirEntry = DirData + 4 + DirSlot * info -> entry_size;
        memcpy(DirEntry, Level1Data + 4, meta -> attrLen);
        memcpy(DirEntry + meta -> attrLen, &BlockID, sizeof(int));
        DirSlot++;
        Error = BF_UnpinBlock(Buffers[0]);
        Pinned[0] = 0;
        if(Error != BF_OK)
        {
            return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
        }
        /* Ενημέρωση μετρητή , dirty και unpin όταν γεμίσει το directory block ή στο τέλος */
        if(DirSlot == info -> max_entries || BlockID == TotalBlocks)
        {
            *(int*)DirData = DirSlot;
            BF_Block_SetDirty(Buffers[1]);
            Error = BF_UnpinBlock(Buffers[1]);
            Pinned[1] = 0;
            if(Error != BF_OK)
            {
                return Cleanup(Buffers, Pinned, TempFileDesc, TempName, Error);
            }
            DirSlot = 0;
        }
    }
    /* Ενημέρωση μεταδεδομένων στο block 0 */
    meta -> dir_first_block = TotalBlocks + 1;
    meta -> dir_blocks = DirBlocksCount;
    meta -> is_sorted = 1;
    info -> iterator_active = 0;
    BF_Block_SetDirty(info -> headerBlock);
    return Cleanup(Buffers, Pinned, TempFileDesc, TempName, BF_OK);
}


// Helper functions (for ISAM_GetNextEntry)

// τα metadata βρίσκονται στο header block, 8 bytes μετά την αρχή του
static ISAM_metadata *getMetadata(ISAM_info *info) {
    return (ISAM_metadata *)(BF_Block_GetData(info->headerBlock) + 8);
}

// διαβάζει το πλήθος ζευγών ενός block (1ου ή 2ου επιπέδου)
static int getBlockCount(char *data) {
    int count;
    // το πλήθος είναι ο πρώτος int του block
    memcpy(&count, data, sizeof(int));
    return count;
}

// επιστρέφει <0, 0, >0 ανάλογα με το αν key1 < key2, key1 == key2, key1 > key2
static int compareKeys(ISAM_info *info, void *key1, void *key2) {
    // attrType == 0 --> το κλειδί είναι int
    if (info->attrType == 0) {
        int a, b;
        // memcpy γιατί οι δείκτες μπορεί να μην είναι ευθυγραμμισμένοι για int
        memcpy(&a, key1, sizeof(int));
        memcpy(&b, key2, sizeof(int));
        if (a < b) {
            return -1;
        } if (a > b) {
            return 1;
        }
        return 0;
    }
    // αλλιώς είναι string, συγκρίνουμε το πολύ attrLen χαρακτήρες
    return strncmp((char *)key1, (char *)key2, getMetadata(info)->attrLen);
}

// βρίσκει που να ξεκινήσει η σάρωση από ποιό block του 1ου επιπέδου
// -1 = error
static int findStartBlock(int fileDesc, ISAM_info *info, int operation, void *value) {
    ISAM_metadata *meta = getMetadata(info);
    BF_ErrorCode file_code;

    BF_Block *block;
    BF_Block_Init(&block);

    // αν δεν βρούμε κανένα κλειδί μικρότερο, ξεκινάμε από το πρώτο block του 1ου επιπέδου
    int start = 1;
    // done = 1 όταν βρεθεί το πρώτο κλειδί που δεν ξεκινά πριν την τιμή (δεν χρειάζεται ν δούμε άλλο)
    int done = 0;

    for (int i = 0; i < meta->dir_blocks && done == 0; i++) { // μέχρι να έχουμε δεί ολα τα blocks και βρουμε το σημειο που ψαχνουμε 
        
        file_code = BF_GetBlock(fileDesc, meta->dir_first_block + i, block); // στο επόμενο block του επιπέδου
        
        if (file_code != BF_OK) {
            BF_PrintError(file_code);
            BF_Block_Destroy(&block);
            return -1; 
        }

        char *data = BF_Block_GetData(block);
        int count = getBlockCount(data);

        for (int slot = 0; slot < count && done == 0; slot++) {
            // κάθε ζεύγος του 2ου επιπέδου είναι (κλειδί, id block του 1ου επιπέδου), μετά τον int του count
            char *entry = data + sizeof(int) + slot * info->entry_size;
            int cmp = compareKeys(info, entry, value);

            // το block ξεκινά πριν από την τιμή που ψάχνουμε,
            // (στο GREATER_THAN το ίσο δεν μας ενδιαφέρει, άρα μπορούμε να το προσπεράσουμε)
            if (cmp < 0 || (cmp == 0 && operation == GREATER_THAN)) {
                // κρατάμε το id του block, το τελευταίο που θα κρατήσουμε είναι το σωστό
                memcpy(&start, entry + meta->attrLen, sizeof(int));
            } else {
                done = 1;
            }
        }

        // unpin σε κάθε block που ανοίγουμε, ακόμα κι αν τελειώσαμε
        file_code = BF_UnpinBlock(block);
        if (file_code != BF_OK) {
            BF_PrintError(file_code);
            BF_Block_Destroy(&block);
            return -1;
        }
    }

    BF_Block_Destroy(&block);
    
    return start;
}

ISAM_ErrorCode ISAM_GetNextEntry(int IndexFileDesc, void *value, int operation, int *retBlockID){
    
    //έγκυρο και ανοιχτό αρχείο, μη NULL δείκτες και σωστό operation
    if (IndexFileDesc < 0 || IndexFileDesc >= BF_MAX_OPEN_FILES || OpenFiles[IndexFileDesc].headerBlock == NULL
        || value == NULL || retBlockID == NULL || operation < EQUAL || operation > GREATER_THAN) {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }
    
    BF_ErrorCode file_code;
    ISAM_info *info = &OpenFiles[IndexFileDesc];
    ISAM_metadata *meta = getMetadata(info); 
    
    // δεν υπάρχει ενεργός iterator ή άλλαξε το operation ή το value --> νεά αναζήτηση
    if (info->iterator_active == 0 || info->iterator_operation != operation
            || compareKeys(info, info->iterator_value, value) != 0) {
        info->iterator_active = 1;
        info->iterator_operation = operation;
    
        // το value αντιγράφεται όσο χρειάζεται γιατί ένα string μπορεί να είναι πιο μικρό από το attrLen
        if (info->attrType == 0) {
            memcpy(info->iterator_value, value, sizeof(int));
        } else {
            strncpy(info->iterator_value, (char *)value, sizeof(info->iterator_value) - 1);
            // το strncpy δεν βάζει πάντα '\0' αν το string είναι μεγάλο
            info->iterator_value[sizeof(info->iterator_value) - 1] = '\0';
        }

        // default: ξεκινάμε από το πρώτο block του 1ου επιπέδου και πρώτο slot
        info->iterator_block = 1;
        info->iterator_slot = 0;

        // το 2ο επίπεδο δείχνει από πού να ξεκινήσουμε (σε sorted)
        // (το LESS_THAN ξεκινά πάντα από την αρχή)
        if (meta->is_sorted == 1 && operation != LESS_THAN) {
            int start = findStartBlock(IndexFileDesc, info, operation, value);
            if (start == -1) {  
                // αν error δεν αφήνουμε ενεργό iterator
                info->iterator_active = 0;
                LastError = ISAM_ERROR;
                return ISAM_ERROR;
            } 
            info->iterator_block = start;
        }
    }

    BF_Block *block;
    BF_Block_Init(&block);

    // finished = 1 όταν στο sorted αρχείο δεν μπορεί να υπάρχει άλλο ταίριασμα
    int finished = 0;
    
    // σάρωση των blocks του 1ου επιπέδου, συνεχίζοντας από εκεί που σταμάτησε η προηγούμενη κλήση
    while (info->iterator_block <= meta->last_block_id) {
        
        file_code = BF_GetBlock(IndexFileDesc, info->iterator_block, block);
        if (file_code != BF_OK) {
            BF_PrintError(file_code);
            BF_Block_Destroy(&block);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
        
        char *data = BF_Block_GetData(block);
        int count = getBlockCount(data);

        while (info->iterator_slot < count && finished == 0) { // όλα τα blocks ή το βρήκα 
            // κάθε ζεύγος είναι (κλειδί, id block δεδομένων), μετά τον int του count
            char *entry = data + sizeof(int) + info->iterator_slot * info->entry_size;
            int cmp = compareKeys(info, entry, value);

            // ο iterator προχωρά πριν επιστρέψουμε
            info->iterator_slot++;

            // αν ταιριάζει το ζεύγος με το operation που ζητησαμε 
            if ((operation == EQUAL && cmp == 0) ||
                (operation == LESS_THAN && cmp < 0) ||
                (operation == GREATER_THAN && cmp > 0)) {
                // επιστρέφουμε το id του block δεδομένων που βρίσκεται μετά το κλειδί
                memcpy(retBlockID, entry + meta->attrLen, sizeof(int));

                // unpin πριν γυρίσουμε, αλλιώς μένει κολλημένο το block στο buffer
                file_code = BF_UnpinBlock(block);
                if (file_code != BF_OK) {
                    BF_PrintError(file_code);
                    BF_Block_Destroy(&block);
                    LastError = ISAM_ERROR;
                    return ISAM_ERROR;
                }

                BF_Block_Destroy(&block);
                return ISAM_OK;
            }

            // αν είναι sorted δεν μπορεί να υπάρχει άλλο ταίριασμα παρακάτω
            if (meta->is_sorted == 1 &&
                ((operation == EQUAL && cmp > 0) || (operation == LESS_THAN && cmp >= 0))) {
                finished = 1;
            }
        }

        // τελειώσαμε με αυτό το block (είτε το διαβάσαμε όλο είτε σταματήσαμε νωρίς)
        file_code = BF_UnpinBlock(block);
        if (file_code != BF_OK) {
            BF_PrintError(file_code);
            BF_Block_Destroy(&block);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }

        if (finished == 1) {
            // βγαίνουμε από το while και τα επόμενα blocks δεν θα ξαναδιαβαστούν
            info->iterator_block = meta->last_block_id + 1;
        } else {
            // επόμενο block, από το πρώτο του slot
            info->iterator_block++;
            info->iterator_slot = 0;
        }
    }
    
    BF_Block_Destroy(&block);

    // δεν υπάρχει άλλο ταίριασμα και κάνουμε reset τον iterator
    info->iterator_active = 0;
    LastError = ISAM_EOVAL;
    
    return ISAM_EOVAL;
}

void ISAM_PrintError(char *ErrorString) {
    const char *message;

    switch(LastError)
    {
        case ISAM_OK:
            message = "no error";
            break;
        case ISAM_ERROR:
            message = "operation failed";
            break;
        case ISAM_EOVAL:
            message = "no more entries satisfy the condition";
            break;
        case ISAM_EOF:
            message = "end of file";
            break;
        default:
            message = "unknown error";
            break;
    }

    if(ErrorString != NULL)
    {
        fprintf(stderr, "%s: %s\n", ErrorString, message);
    }
    else
    {
        fprintf(stderr, "%s\n", message);
    }
}

void ISAM_Close(){
    for(int i = 0; i < BF_MAX_OPEN_FILES; i++)
    {
        if(OpenFiles[i].headerBlock != NULL)
        {
            ISAM_CloseIndexFile(i);
        }
    }
}