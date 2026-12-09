#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "hp_file.h"
#include "record.h"

/* Τα αρχεία βάσης δημιουργούνται στον κατάλογο DBs/ του project */
#define DB_FILE "DBs/myheap.db"

/*
 * O driver της ασκησης.
 *
 * Το εκτελέσιμο πρέπει να διαβάζει τις εγγραφές που αποθηκεύει από ένα αρχείο
 * κειμένου, το οποίο υποδεικνύεται με τη σημαία -i:
 *
 *     ./bin/myheap -i inputs/records.txt
 *
 * Κάθε γραμμή του αρχείου περιέχει μία εγγραφή, με τα πεδία χωρισμένα με κενά
 * και στη σειρά που έχουν στη δομή Record:
 *
 *     id firstname lastname postcode city
 *     151 Dimitra Stasinou 12376 Ioannina
 *
 * Ο driver θα πρέπει να δημιουργεί το αρχείο σωρού, να εισάγει σε αυτό τις
 * εγγραφές του αρχείου εισόδου, και να επιδεικνύει τη λειτουργία των
 * συναρτήσεων του API.
 */


int main(int argc, char *argv[]) {
  // έλεγχος ορισμάτων ./bin/myheap -i inputfile.txt
  if (argc != 3 || strcmp(argv[1], "-i") != 0) {
    fprintf(stderr, "Usage: %s -i inputfile.txt\n", argv[0]);
    return EXIT_FAILURE;
  }

  FILE *inputfile = fopen(argv[2], "r");
  if (inputfile == NULL) {
    fprintf(stderr, "Cannot open %s\n", argv[2]);
    return EXIT_FAILURE;
  }

  // αρχικοποιηση σε επιπέδου BF
  BF_ErrorCode bf_code = BF_Init(LRU);
  if (bf_code != BF_OK) {
    BF_PrintError(bf_code);
    fclose(inputfile);
    return EXIT_FAILURE;
  }

  // δημιουργία και άνοιγμα του heap file
  int fileDesc;

  if (HP_CreateFile(DB_FILE) != HP_OK) {
    fprintf(stderr, "Cannot create heap file\n");
    fclose(inputfile);
    BF_Close();
    return EXIT_FAILURE;
  }

  if (HP_OpenFile(DB_FILE, &fileDesc) != HP_OK) {
    fprintf(stderr, "Cannot open heap file\n");
    fclose(inputfile);
    BF_Close();
    return EXIT_FAILURE;
  }

  // εισάγωγουμε μία εγγραφή ανά γραμμή του αρχείου εισόδου
  Record record;
  memset(&record, 0, sizeof(Record));

  while (fscanf(inputfile, "%d %s %s %d %s", &record.id, record.firstname,
                record.lastname, &record.postcode, record.city) == 5) {
    if (HP_InsertEntry(fileDesc, record) != HP_OK) {
      fprintf(stderr, "Cannot insert record with id %d\n", record.id);
    }
  }
  fclose(inputfile);

  // εκτυπωση ολων των εγγραφών
  printf("--- All records ---\n");
  HP_PrintAllEntries(fileDesc, NULL, NULL);

  // εκτύπωση με κριτήριο (πχ id = 151)
  int id = 151;
  printf("\n--- Records with id = 151 ---\n");
  HP_PrintAllEntries(fileDesc, "id", &id);
  
  // η εγγραφή στο block 2, θεση 4
  Record found;
  printf("\n--- Entry at block 2, position 4 ---\n");
  if (HP_GetEntry(fileDesc, 2, 4, &found) == HP_OK) {
    printRecord(found);
  }

  // επιστρέφει μία εγγραφή με id 151 σε κάθε κλήση, (μέχρι HP_EOF)
  printf("\n--- Next records with id = 151 ---\n");
  while (HP_GetNextRecordWithID(fileDesc, &found, &id) == HP_OK) {
    printRecord(found);
  }

  // κλείσιμο του αρχείου 
  HP_CloseFile(fileDesc);
  // κλείσιμο στο επίπεδο BF.
  BF_Close();

  return EXIT_SUCCESS;
}
