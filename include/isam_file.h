#ifndef ISAM_FILE_H
#define ISAM_FILE_H

#include "record.h"
#include "bf.h"

#define ISAM_BUFFERS_FOR_SORTING 50

/* Κωδικοί επιστροφής των συναρτήσεων του επιπέδου ISAM */
typedef enum ISAM_ErrorCode {
  ISAM_OK,
  ISAM_ERROR,
  ISAM_EOVAL,
  ISAM_EOF
} ISAM_ErrorCode;

/* Τελεστές σύγκρισης της ISAM_GetNextEntry */
#define EQUAL        1
#define LESS_THAN    2
#define GREATER_THAN 3

/* Μέγιστος αριθμός blocks που επιτρέπεται να είναι pinned ταυτόχρονα
   κατά την ISAM_SortAscending (η τιμή θα αλλάξει στην εξέταση, 3 έως 200) */
#define ISAM_BUFFERS_FOR_SORTING 50

typedef struct ISAM_metadata {
    char attrName[20];      // "id", "firstname", "lastname", "postcode" ή "city"
    int attrLen;            // 4, 25, 20, 4, 20

    int last_block_id;      // τελευταίο block του 1ου επιπέδου
    
    int is_sorted;

    int dir_first_block;    // πρώτο block του 2ου επιπέδου (μετά το sort)
    int dir_blocks;         // πλήθος blocks του 2ου επιπέδου
} ISAM_metadata;

typedef struct ISAM_info {
    int fileDesc;
    BF_Block *headerBlock;

    char fileName[100];     // για να ελέγχει η ISAM_DestroyIndex αν το αρχείο είναι ανοιχτό
    int attrType;           // 0 = int (id, postcode), 1 = string (firstname, lastname, city)

    int entry_size;         // attrLen + sizeof(int)
    int max_entries;        // ζεύγη [key, blockid] ανά block

    int iterator_active;
    int iterator_operation;
    char iterator_value[25];
    int iterator_block;
    int iterator_slot;
} ISAM_info;

ISAM_ErrorCode ISAM_CreateIndex(const char *fileName, const char *attrName, const int attrLen);

ISAM_ErrorCode ISAM_DestroyIndex(const char *IndexFileName);

ISAM_ErrorCode ISAM_OpenIndexFile(const char *IndexFileName, int *IndexFileDesc);

ISAM_ErrorCode ISAM_CloseIndexFile(int IndexFileDesc);

ISAM_ErrorCode ISAM_InsertEntry(int IndexFileDesc, void *entryValue, void *entryBlockID);

ISAM_ErrorCode ISAM_SortAscending(int IndexFileDesc);

ISAM_ErrorCode ISAM_GetNextEntry(int IndexFileDesc, void *value, int operation, int *retBlockID);

void ISAM_PrintError(char *ErrorString);

void ISAM_Close();

#endif  // ISAM_FILE_H