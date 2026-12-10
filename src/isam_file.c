//isam_file.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "isam_file.h"

static ISAM_info OpenFiles[BF_MAX_OPEN_FILES];

// ο κωδικός του τελευταίου σφάλματος, για την ISAM_PrintError
static ISAM_ErrorCode LastError = ISAM_OK;

/* Βοηθητικό macro: καλεί μια συνάρτηση του επιπέδου BF και, σε περίπτωση
   σφάλματος, εκτυπώνει την περιγραφή του και επιστρέφει HP_ERROR */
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

    BF_ErrorCode file_code;
    int file_desc;

    // το όνομα του ευρετηρίου είναι fileName-attrName.isam
    char indexName[100];
    int len = snprintf(indexName, sizeof(indexName), "%s-%s.isam", fileName, attrName);
    if (len < 0 || len >= (int)sizeof(indexName)) {
        fprintf(stderr, "Index file name is too long\n");
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    // αν το αρχείο υπάρχει ήδη η BF_CreateFile επιστρέφει σφάλμα
    CALL_BF(BF_CreateFile(indexName));

    CALL_BF(BF_OpenFile(indexName, &file_desc));

    BF_Block *block;
    BF_Block_Init(&block);

    file_code = BF_AllocateBlock(file_desc, block);
    if (file_code != BF_OK) {
        BF_PrintError(file_code);
        BF_Block_Destroy(&block);
        BF_CloseFile(file_desc);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    char *data = BF_Block_GetData(block);

    // το block 0 κρατάει "ISAMFILE" και τα μεταδεδομένα
    memset(data, 0, BF_BLOCK_SIZE);
    memcpy(data, "ISAMFILE", 8);

    ISAM_metadata *meta = (ISAM_metadata *)(data + 8);
    strncpy(meta->attrName, attrName, sizeof(meta->attrName) - 1);
    meta->attrLen = attrLen;
    // τα last_block_id, is_sorted, dir_first_block, dir_blocks είναι 0 από το memset

    BF_Block_SetDirty(block);

    file_code = BF_UnpinBlock(block);
    if (file_code != BF_OK) {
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


ISAM_ErrorCode ISAM_DestroyIndex(const char *IndexFileName) {
    if (IndexFileName == NULL) {
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    // αν το αρχείο είναι ανοιχτό δεν μπορεί να διαγραφεί
    for (int i = 0; i < BF_MAX_OPEN_FILES; i++) {
        if (OpenFiles[i].headerBlock != NULL && strcmp(OpenFiles[i].fileName, IndexFileName) == 0) {
            fprintf(stderr, "%s is open and cannot be destroyed\n", IndexFileName);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
    }

    // διαγραφή από το σύστημα αρχείων
     if (remove(IndexFileName) != 0) {
        perror(IndexFileName);
        LastError = ISAM_ERROR;
        return ISAM_ERROR;
    }

    return ISAM_OK;
}

ISAM_ErrorCode ISAM_OpenIndexFile(const char *IndexFileName, int *IndexFileDesc){
    if(IndexFileDesc == NULL || IndexFileName == NULL)
    {
        return ISAM_ERROR;
    }

    CALL_BF(BF_OpenFile(IndexFileName, IndexFileDesc));
    if(*IndexFileDesc < 0 || *IndexFileDesc > BF_MAX_OPEN_FILES - 1 || OpenFiles[*IndexFileDesc].headerBlock != NULL)
    {
        BF_CloseFile(*IndexFileDesc);
        return ISAM_ERROR;
    }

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
    strncpy(info -> fileName, IndexFileName, 100);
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
        ErrorCode = BF_GetBlock(IndexFileDesc, meta -> last_block_id, Block);
        if(ErrorCode != BF_OK)
        {
            BF_Block_Destroy(&Block);
            LastError = ISAM_ERROR;
            return ISAM_ERROR;
        }
        BlockData = BF_Block_GetData(Block);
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
    int slot = (*(int*)BlockData) - 1;
    memcpy(BlockData + sizeof(int) + info -> entry_size * slot, entryValue, meta -> attrLen);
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

ISAM_ErrorCode ISAM_SortAscending(int IndexFileDesc){
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_GetNextEntry(int IndexFileDesc, void *value, int operation, int *retBlockID){
    return ISAM_OK;
}

void ISAM_PrintError(char *ErrorString) {
    const char *message;

    switch (LastError) {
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

    if (ErrorString != NULL) {
        fprintf(stderr, "%s: %s\n", ErrorString, message);
    } else {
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