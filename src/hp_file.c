//hp_file.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "block_records.h"
#include "hp_file.h"
#include "record.h"

/* Βοηθητικό macro: καλεί μια συνάρτηση του επιπέδου BF και, σε περίπτωση
   σφάλματος, εκτυπώνει την περιγραφή του και επιστρέφει HP_ERROR */
#define CALL_BF(call)         \
  {                           \
    BF_ErrorCode code = call; \
    if (code != BF_OK) {      \
      BF_PrintError(code);    \
      return HP_ERROR;        \
    }                         \
  }

static HP_info open_files[BF_MAX_OPEN_FILES];

// διαβάζει το πλήθος εγγραφών ενός data block
static int getBlockCount(char *data) {
  int count;
  memcpy(&count, data + RECORDS_PER_BLOCK * sizeof(Record), sizeof(int));
  return count;
}

static int recordMatches(Record record, char *fieldName, void *value) {

  if (strcmp(fieldName, "id") == 0) {
    return record.id == *(int *)value;
  }
  if (strcmp(fieldName, "postcode") == 0) {
    return record.postcode == *(int *)value;
  }
  if (strcmp(fieldName, "firstname") == 0) {
    return strcmp(record.firstname, (char *)value) == 0;
  }
  if (strcmp(fieldName, "lastname") == 0) {
    return strcmp(record.lastname, (char *)value) == 0;
  }
  if (strcmp(fieldName, "city") == 0) {
    return strcmp(record.city, (char *)value) == 0;
  }
  return -1; // αν το πεδιο δεν υπαρχει 
}


HP_ErrorCode HP_CreateFile(const char *fileName) {
  /* TODO: δημιουργήστε το αρχείο, δεσμεύστε το πρώτο μπλοκ και αποθηκεύστε
     εκεί ένα στιγμιότυπο της HP_info */
  BF_ErrorCode file_code;
  int file_desc;

  file_code = BF_CreateFile(fileName);
  if(file_code != BF_OK){
    BF_PrintError(file_code);
    return HP_ERROR;
  }
  
  file_code = BF_OpenFile(fileName,&file_desc);
  if(file_code != BF_OK){
    BF_PrintError(file_code);
    return HP_ERROR;
  }

  BF_Block *block;
  BF_Block_Init(&block);

  file_code = BF_AllocateBlock(file_desc, block);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    BF_CloseFile(file_desc);
    return HP_ERROR;
  }
  
  char *data = BF_Block_GetData(block);

  int last_block_id = 0;
  memset(data, 0, BF_BLOCK_SIZE);
  memcpy(data, "HEAPFILE", 8);
  memcpy(data + 8, &last_block_id, sizeof(int));
  
  BF_Block_SetDirty(block);
  
  file_code = BF_UnpinBlock(block);
  if(file_code != BF_OK){
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    BF_CloseFile(file_desc);
    return HP_ERROR;
  }

  BF_Block_Destroy(&block);

  file_code = BF_CloseFile(file_desc);
  if (file_code != BF_OK) {
      BF_PrintError(file_code);
      return HP_ERROR;
  }

  return HP_OK;
}

HP_ErrorCode HP_OpenFile(const char *fileName, int *fileDesc) {
  /* TODO: ανοίξτε το αρχείο, διαβάστε τα μεταδεδομένα από το πρώτο μπλοκ και
     ελέγξτε ότι πρόκειται όντως για αρχείο σωρού */
  BF_ErrorCode file_code;
  
  file_code = BF_OpenFile(fileName,fileDesc);
  if(file_code != BF_OK){
    BF_PrintError(file_code);
    return HP_ERROR;
  }

  BF_Block *block;
  BF_Block_Init(&block);

  file_code = BF_GetBlock(*fileDesc, 0, block);
  if(file_code != BF_OK){
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    BF_CloseFile(*fileDesc);
    return HP_ERROR;
  }
  
  char *data = BF_Block_GetData(block);
  

  // αν δεν ξεκιναει με "HEAPFILE" δεν ειναι αρχειο σωρου
  if (memcmp(data, "HEAPFILE", 8) != 0) {
    fprintf(stderr, "%s is not a heap file\n", fileName);
    BF_UnpinBlock(block);
    BF_Block_Destroy(&block);
    BF_CloseFile(*fileDesc);
    return HP_ERROR;
  }

  HP_info *info = &open_files[*fileDesc];

  info->fileDesc = *fileDesc;
  info->headerBlock = block; // το block 0 μένει pinned μέχρι το HP_CloseFile
  memcpy(&info->last_block_id, data + 8, sizeof(int));
  info->max_records = RECORDS_PER_BLOCK;
  
  // αρχικοποιηση του iterator
  info->iterator_active = 0;
  info->iterator_id = 0;
  info->iterator_block = 1;
  info->iterator_slot = 0;

  return HP_OK;
}

HP_ErrorCode HP_CloseFile(int fileDesc) {
  /* TODO: γράψτε στον δίσκο ό,τι εκκρεμεί και κλείστε το αρχείο */
  if (fileDesc < 0 || fileDesc >= BF_MAX_OPEN_FILES || open_files[fileDesc].headerBlock == NULL) {
    return HP_ERROR;
  }

  BF_ErrorCode file_code;
  HP_info *info = &open_files[fileDesc];
  
  // Unpin block 0
  file_code = BF_UnpinBlock(info->headerBlock);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    return HP_ERROR;
  }
  
  BF_Block_Destroy(&info->headerBlock);
  info->headerBlock = NULL;

  file_code = BF_CloseFile(fileDesc);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    return HP_ERROR;
  }
  
  return HP_OK;
}

HP_ErrorCode HP_InsertEntry(int fileDesc, Record record) {
  /* TODO: βρείτε ή δεσμεύστε το κατάλληλο μπλοκ και αντιγράψτε εκεί την
     εγγραφή με την blockSetRecord. Μην ξεχάσετε να ενημερώσετε τα
     μεταδεδομένα του αρχείου. */
  if (fileDesc < 0 || fileDesc >= BF_MAX_OPEN_FILES || open_files[fileDesc].headerBlock == NULL) {
    return HP_ERROR;
  }

  BF_ErrorCode file_code;
  HP_info *info = &open_files[fileDesc];

  BF_Block *block;
  BF_Block_Init(&block);

  char *data;
  int count = 0;
  int new_block = 0;
  
  if (info->last_block_id == 0) {
    // δεν υπάρχει ακόμα κανένα data block
    new_block = 1;
  } else {
    file_code = BF_GetBlock(fileDesc, info->last_block_id, block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }

    data = BF_Block_GetData(block);
    count = getBlockCount(data);
    
    // αν το τελευταίο block είναι γεμάτο χρειαζόμαστε καινούριο
    if (count >= info->max_records) {
      file_code = BF_UnpinBlock(block);
      if (file_code != BF_OK) {
        BF_PrintError(file_code);
        BF_Block_Destroy(&block);
        return HP_ERROR;
      }
      new_block = 1;
    }
  }

  if (new_block == 1) {
    file_code = BF_AllocateBlock(fileDesc, block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }
    
    data = BF_Block_GetData(block);
    memset(data, 0, BF_BLOCK_SIZE);
    count = 0;

    // ενημέρωση των μεταδεδομένων στο block 0
    info->last_block_id++;
    char *header_data = BF_Block_GetData(info->headerBlock);
    memcpy(header_data + 8, &info->last_block_id, sizeof(int));
    BF_Block_SetDirty(info->headerBlock);
  }

  // η εγγραφή μπαίνει στην πρώτη ελεύθερη θέση δλδ στη θέση count
  if (blockSetRecord(block, count, record) != 0) {
    BF_UnpinBlock(block);
    BF_Block_Destroy(&block);
    return HP_ERROR;
  }

  count++;
  memcpy(data + RECORDS_PER_BLOCK * sizeof(Record), &count, sizeof(int));
  BF_Block_SetDirty(block);

  file_code = BF_UnpinBlock(block);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    return HP_ERROR;
  }

  BF_Block_Destroy(&block);

  return HP_OK;
}

HP_ErrorCode HP_PrintAllEntries(int fileDesc, char *fieldName, void *value) {
  /* TODO: διατρέξτε τα μπλοκ του αρχείου και εκτυπώστε τις εγγραφές που στο
     πεδίο fieldName έχουν τιμή value. Αν value == NULL, εκτυπώστε τις όλες. */
  if (fileDesc < 0 || fileDesc >= BF_MAX_OPEN_FILES || open_files[fileDesc].headerBlock == NULL ) {
    return HP_ERROR;
  }

  BF_ErrorCode file_code;
  HP_info *info = &open_files[fileDesc];

  BF_Block *block;
  BF_Block_Init(&block);

  char *data;
  int count;

  // τα data blocks είναι από το 1 μέχρι το last_block_id
  for (int i = 1; i <= info->last_block_id; i++) {
    file_code = BF_GetBlock(fileDesc, i, block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }

    data = BF_Block_GetData(block);
    count = getBlockCount(data);

    for (int slot = 0; slot < count; slot++) {
      Record record;
      blockGetRecord(block, slot, &record);

      if (value == NULL) {
        printRecord(record);
      }
      else {
        int match = recordMatches(record, fieldName, value);
        if (match == -1) {
          fprintf(stderr, "%s is not a valid field name\n", fieldName);
          BF_UnpinBlock(block);
          BF_Block_Destroy(&block);
          return HP_ERROR;
        }
        if (match == 1) {
          printRecord(record);
        }
      }
    }

    file_code = BF_UnpinBlock(block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }
  }

  BF_Block_Destroy(&block);

  return HP_OK;
}

HP_ErrorCode HP_GetEntry(int fileDesc, int blockid, int position,Record *record) {
  /* TODO: φέρτε το μπλοκ blockid και διαβάστε την εγγραφή της θέσης position
     με την blockGetRecord */
  if (fileDesc < 0 || fileDesc >= BF_MAX_OPEN_FILES || open_files[fileDesc].headerBlock == NULL || record == NULL) {
    return HP_ERROR;
  }

  // αν δεν βρεθεί εγγραφή το περιεχόμενο του record είναι μηδενικό
  memset(record, 0, sizeof(Record));
  
  BF_ErrorCode file_code;
  HP_info *info = &open_files[fileDesc];

  if (blockid < 1 || blockid > info->last_block_id) { // γιατί το block 0 είναι τα metadata
    return HP_ERROR;
  }

  BF_Block *block;
  BF_Block_Init(&block);

  file_code = BF_GetBlock(fileDesc, blockid, block);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    return HP_ERROR;
  }

  char *data = BF_Block_GetData(block);
  int count = getBlockCount(data);

  // υπάρχει εγγραφή μόνο στις θέσεις 0..count-1
  if (position < 0 || position >= count) {
    BF_UnpinBlock(block);
    BF_Block_Destroy(&block);
    return HP_ERROR;
  }

  blockGetRecord(block, position, record);

  file_code = BF_UnpinBlock(block);
  if (file_code != BF_OK) {
    BF_PrintError(file_code);
    BF_Block_Destroy(&block);
    return HP_ERROR;
  }

  BF_Block_Destroy(&block);

  return HP_OK;
}

HP_ErrorCode HP_GetNextRecordWithID(int fileDesc, Record *record, void *value) {
  /* TODO: υλοποιήστε τον iterator. Η κατάσταση του (πού σταμάτησε η
     προηγούμενη κλήση) πρέπει να επιβιώνει ανάμεσα στις κλήσεις. */
  if (fileDesc < 0 || fileDesc >= BF_MAX_OPEN_FILES || open_files[fileDesc].headerBlock == NULL || record == NULL || value == NULL) {
    return HP_ERROR;
  }

  BF_ErrorCode file_code;
  HP_info *info = &open_files[fileDesc];
  int id = *(int *)value;

  //ο iterator ξεκινά από την αρχή του αρχείου
  if (info->iterator_active == 0 || info->iterator_id != id) {
    info->iterator_active = 1;
    info->iterator_id = id;
    info->iterator_block = 1;
    info->iterator_slot = 0;
  }

  BF_Block *block;
  BF_Block_Init(&block);

  while (info->iterator_block <= info->last_block_id) {
    file_code = BF_GetBlock(fileDesc, info->iterator_block, block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }

    char *data = BF_Block_GetData(block);
    int count = getBlockCount(data);

    while (info->iterator_slot < count) {
      Record current;
      blockGetRecord(block, info->iterator_slot, &current);

      // ο iterator προχωρά πριν επιστρέψουμε (ώστε η επόμενη κλήση να συνεχίσει από την επόμενη θέση)
      info->iterator_slot++;

      if (current.id == id) {
        *record = current;

        file_code = BF_UnpinBlock(block);
        if (file_code != BF_OK) {
          BF_PrintError(file_code);
          BF_Block_Destroy(&block);
          return HP_ERROR;
        }

        BF_Block_Destroy(&block);
        return HP_OK;
      }
    }

    file_code = BF_UnpinBlock(block);
    if (file_code != BF_OK) {
      BF_PrintError(file_code);
      BF_Block_Destroy(&block);
      return HP_ERROR;
    }

    info->iterator_block++;
    info->iterator_slot = 0;
  }

  BF_Block_Destroy(&block);

  //κάνουμε reset τον iterator για την επόμενη αναζήτηση
  info->iterator_active = 0;

  return HP_EOF;
}
