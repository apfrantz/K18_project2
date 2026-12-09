//isam_file.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "isam_file.h"

static ISAM_info open_indexes[BF_MAX_OPEN_FILES];

// ο κωδικός του τελευταίου σφάλματος, για την ISAM_PrintError
static ISAM_ErrorCode last_error = ISAM_OK;


ISAM_ErrorCode ISAM_CreateIndex(const char *fileName, const char *attrName, const int attrLen) {
  if (fileName == NULL || attrName == NULL || attrLen <= 0) {
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  BF_ErrorCode file_code;
  int file_desc;

  // το όνομα του ευρετηρίου είναι fileName-attrName.isam
  char indexName[100];
  int len = snprintf(indexName, sizeof(indexName), "%s-%s.isam", fileName, attrName);
  if (len < 0 || len >= (int)sizeof(indexName)) {
    fprintf(stderr, "Index file name is too long\n");
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  // if file already exists BF_CreateFile returns error
  file_code = BF_CreateFile(indexName);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  file_code = BF_OpenFile(indexName, &file_desc);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  BF_Block *block;
  BF_Block_Init(&block);

  file_code = BF_AllocateBlock(file_desc, block);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    BF_CloseFile(file_desc);
    last_error = ISAM_ERROR;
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
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  BF_Block_Destroy(&block);

  file_code = BF_CloseFile(file_desc);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    last_error = ISAM_ERROR;
    return ISAM_ERROR;
  }

  return ISAM_OK;
}


ISAM_ErrorCode ISAM_DestroyIndex(const char *IndexFileName){
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_OpenIndexFile(const char *IndexFileName, int *IndexFileDesc){
    return ISAM_OK;
   
}

ISAM_ErrorCode ISAM_CloseIndexFile(int IndexFileDesc){
    return ISAM_OK;

}

ISAM_ErrorCode ISAM_InsertEntry(int IndexFileDesc, void *entryValue, void *entryBlockID){
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_SortAscending(int IndexFileDesc){
    return ISAM_OK;
}

ISAM_ErrorCode ISAM_GetNextEntry(int IndexFileDesc, void *value, int operation, int *retBlockID){
    return ISAM_OK;
}

void ISAM_PrintError(char *ErrorString){

}

void ISAM_Close(){

}

