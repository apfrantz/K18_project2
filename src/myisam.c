//myisam.c -- driver

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "hp_file.h"
#include "isam_file.h"
#include "record.h"

int main(int argc, char *argv[]) {
  char *inputFile = NULL;   // -i
  char *relation = NULL;    // -r
  char *indexName = NULL;   // -x
  char *value = NULL;       // -v
  int domain = 0;           // -d (default 0 = id)
  int operation = 1;        // -o (default 1 = EQUAL)
  int onlyCount = 0;        // -y

  // διάβασμα των ορισμάτων: κάθε σημαία ακολουθείται από την τιμή της (εκτός από το -y)
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-i") == 0) { inputFile = argv[++i]; }
    else if (strcmp(argv[i], "-r") == 0) { relation = argv[++i]; }
    else if (strcmp(argv[i], "-d") == 0) { domain = atoi(argv[++i]); }
    else if (strcmp(argv[i], "-x") == 0) { indexName = argv[++i]; }
    else if (strcmp(argv[i], "-o") == 0) { operation = atoi(argv[++i]); }
    else if (strcmp(argv[i], "-v") == 0) { value = argv[++i]; }
    else if (strcmp(argv[i], "-y") == 0) { onlyCount = 1; }
  }

  // TODO: BF_Init(LRU)

  if (inputFile != NULL) {
    // ΛΕΙΤΟΥΡΓΙΑ 1: δημιουργία
    // TODO: HP_CreateFile + HP_OpenFile για το relation
    // TODO: ISAM_CreateIndex + ISAM_OpenIndexFile για το domain
    // TODO: για κάθε γραμμή του inputFile (fscanf όπως στην Άσκηση 1):
    //         HP_InsertEntry, μετά BF_GetBlockCounter(fd, &n), blockid = n - 1,
    //         μετά ISAM_InsertEntry(indexFd, &κλειδί του domain, &blockid)
    // TODO: ISAM_SortAscending
    // TODO: κλείσιμο ISAM και HP αρχείου
  }
  else {
    // ΛΕΙΤΟΥΡΓΙΑ 2: αναζήτηση
    // TODO: αν δεν υπάρχει -x: σειριακή αναζήτηση στο data file
    // TODO: αλλιώς ISAM_OpenIndexFile + βρόχος ISAM_GetNextEntry μέχρι ISAM_EOVAL,
    //       και για κάθε blockid έλεγχος ΟΛΩΝ των εγγραφών του block (HP_GetEntry)
    // TODO: αν onlyCount: τύπωσε μόνο το πλήθος, αλλιώς τις εγγραφές
  }

  // TODO: BF_Close()
  // TODO: τύπωσε σε νέα γραμμή: >> Total I/Os: number

  return EXIT_SUCCESS;
}