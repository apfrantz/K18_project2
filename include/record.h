#ifndef RECORD_H
#define RECORD_H

#include "bf.h"

extern int TotalIOS;

#define BF_GetBlock(fd, number, block) (TotalIOS++, BF_GetBlock((fd), (number), (block)))
#define BF_AllocateBlock(fd, block) (TotalIOS++, BF_AllocateBlock((fd), (block)))

typedef struct Record {
  int id;
  char firstname[25];
  char lastname[20];
  int postcode;
  char city[20];
} Record;

/* Δημιουργεί μια εγγραφή με τυχαία στοιχεία και αύξοντα id */
Record randomRecord();

/* Εκτυπώνει μια εγγραφή στη μορφή (id,firstname,lastname,postcode,city) */
void printRecord(Record record);

#endif  // RECORD_H
