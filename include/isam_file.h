#ifndef ISAM_FILE_H
#define ISAM_FILE_H

#include "bf.h"
#include "record.h"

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
    char attrName[20];      // Όνομα πεδίου κλειδιού: "id", "firstname", "lastname", "postcode" ή "city"
    int attrLen;            // Μήκος κλειδιού σε bytes (4, 25, 20, 4, 20)

    int last_block_id;      // Αναγνωριστικό ID του τελευταίου block του 1ου επιπέδου
    int is_sorted;          // 1 αν το ευρετήριο έχει ταξινομηθεί, αλλιώς 0

    int dir_first_block;    // ID του πρώτου block του 2ου επιπέδου (μετά το sort)
    int dir_blocks;         // Συνολικό πλήθος blocks του 2ου επιπέδου
} ISAM_metadata;

/* Δομή διαχείρισης στη μνήμη για κάθε ανοιχτό αρχείο ευρετηρίου ISAM */
typedef struct ISAM_info {
    int fileDesc;           // Περιγραφέας ανοιχτού αρχείου από το επίπεδο BF
    BF_Block *headerBlock;  // Δείκτης στο block 0, ο οποίος παραμένει pinned όσο το αρχείο είναι ανοιχτό

    char fileName[100];     // Όνομα αρχείου .isam για να ελέγχει η ISAM_DestroyIndex αν το αρχείο είναι ανοιχτό
    int attrType;           // 0 = int (id, postcode), 1 = string (firstname, lastname, city)

    int entry_size;         // Μέγεθος κάθε ζεύγους [key, blockID] σε bytes attrLen + sizeof(int)
    int max_entries;        // Μέγιστος αριθμός ζευγών [key, blockid] ανά block

    /* Κατάσταση iterator για διαδοχικές κλήσεις της ISAM_GetNextEntry */
    int iterator_active;       // 1 αν υπάρχει ενεργή σάρωση σε εξέλιξη, 0 διαφορετικά
    int iterator_operation;    // Τελεστής σύγκρισης της τρέχουσας αναζήτησης (EQUAL, LESS_THAN, GREATER_THAN)
    char iterator_value[30];   // Τιμή - στόχος της τρέχουσας αναζήτησης
    int iterator_block;        // Block του 1ου επιπέδου που εξετάζει ο iterator
    int iterator_slot;         // Επόμενο slot καταχώρησης μέσα στο iterator_block
} ISAM_info;

/* Δημιουργεί και αρχικοποιεί ένα νέο, κενό αρχείο ευρετηρίου με όνομα <fileName>-<attrName>.isam.
   Αρχικοποιεί το block 0 με την υπογραφή "ISAMFILE" και τα μεταδεδομένα του πεδίου. 
   Επιστρέφει ISAM_OK ή ISAM_ERROR αν το αρχείο υπάρχει ήδη ή αποτύχει η δημιουργία */
ISAM_ErrorCode ISAM_CreateIndex(const char *fileName, const char *attrName, const int attrLen);

/* Διαγράφει το αρχείο ευρετηρίου IndexFileName, εφόσον δεν είναι ανοιχτό.
   Επιστρέφει ISAM_OK σε επιτυχία ή ISAM_ERROR αν είναι ανοιχτό ή αποτύχει η διαγραφή. */
ISAM_ErrorCode ISAM_DestroyIndex(const char *IndexFileName);

/* Ανοίγει το αρχείο ευρετηρίου IndexFileName, ελέγχει την εγκυρότητά του ("ISAMFILE"),
   κρατά pinned το Block 0 και αρχικοποιεί τη δομή ISAM_info στον πίνακα ανοιχτών αρχείων.
   Επιστρέφει τον περιγραφέα μέσω του IndexFileDesc και επιστρέφει ISAM_OK ή ISAM_ERROR. */
ISAM_ErrorCode ISAM_OpenIndexFile(const char *IndexFileName, int *IndexFileDesc);

/* Κλείνει το ανοιχτό αρχείο ευρετηρίου IndexFileDesc, κάνει unpin και destroy το Block 0
   και καθαρίζει την αντίστοιχη εγγραφή στη μνήμη. Επιστρέφει ISAM_OK ή ISAM_ERROR. */
ISAM_ErrorCode ISAM_CloseIndexFile(int IndexFileDesc);

/* Εισάγει ένα νέο ζεύγος (entryValue, entryBlockID) στο τέλος του 1ου επιπέδου του ευρετηρίου.
   Επιτρέπεται μόνο όσο το ευρετήριο είναι αταξινόμητο (is_sorted == 0).
   Επιστρέφει ISAM_OK ή ISAM_ERROR (π.χ. αν το ευρετήριο είναι ήδη ταξινομημένο). */
ISAM_ErrorCode ISAM_InsertEntry(int IndexFileDesc, void *entryValue, void *entryBlockID);

/* Ταξινομεί σε αύξουσα σειρά όλες τις καταχωρήσεις του 1ου επιπέδου με external merge sort,
   χρησιμοποιώντας έως ISAM_BUFFERS_FOR_SORTING buffers και κατασκευάζει το 2ο επίπεδο directory.
   Αν είναι ήδη ταξινομημένο, δεν εκτελεί καμία αλλαγή και επιστρέφει ISAM_OK. */
ISAM_ErrorCode ISAM_SortAscending(int IndexFileDesc);

/* Επιστρέφει μέσω του retBlockID το επόμενο blockID του αρχείου δεδομένων που αντιστοιχεί
   σε κλειδί που ικανοποιεί τη συνθήκη (key <operation> value). Χρησιμοποιεί το 2ο επίπεδο
   αν το ευρετήριο είναι ταξινομημένο, αλλιώς σαρώνει σειριακά το 1ο επίπεδο.
   Επιστρέφει ISAM_OK όσο βρίσκει αποτελέσματα, ISAM_EOVAL όταν εξαντληθούν, ή ISAM_ERROR. */
ISAM_ErrorCode ISAM_GetNextEntry(int IndexFileDesc, void *value, int operation, int *retBlockID);

/* Εκτυπώνει στο stderr περιγραφή του τελευταίου σφάλματος που σημειώθηκε
   στο επίπεδο ISAM, με πρόθεμα το ErrorString αν δεν είναι NULL. */
void ISAM_PrintError(char *ErrorString);

/* Κλείνει όλα τα τυχόν ανοιχτά αρχεία ευρετηρίου ISAM */
void ISAM_Close();

#endif  // ISAM_FILE_H