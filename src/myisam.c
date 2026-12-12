// myisam.c -- driver

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "hp_file.h"
#include "isam_file.h"
#include "record.h"

static void GetDomain(int domain, char **attrName, int *attrLen)
{
  switch (domain)
  {
  case 0:
    *attrName = "id";
    *attrLen = sizeof(int);
    break;
  case 1:
    *attrName = "firstname";
    *attrLen = 25;
    break;
  case 2:
    *attrName = "lastname";
    *attrLen = 20;
    break;
  case 3:
    *attrName = "postcode";
    *attrLen = sizeof(int);
    break;
  case 4:
    *attrName = "city";
    *attrLen = 20;
    break;
  default:
    fprintf(stderr, "Invalid domain: %d\n", domain);
    exit(EXIT_FAILURE);
  }
}

static void *GetKeyPointer(Record *record, int domain)
{
  switch (domain)
  {
  case 0:
    return &record -> id;
  case 1:
    return record -> firstname;
  case 2:
    return record -> lastname;
  case 3:
    return &record -> postcode;
  case 4:
    return record -> city;
  default:
    return NULL;
  }
}

int main(int argc, char *argv[])
{
  char *inputFile = NULL; // -i
  char *relation = NULL;  // -r
  char *indexName = NULL; // -x
  char *value = NULL;     // -v
  int domain = 0;         // -d (default 0 = id)
  int hasDomain = 0;
  int operation = 1; // -o (default 1 = EQUAL)
  int onlyCount = 0; // -y

  // διάβασμα των ορισμάτων: κάθε σημαία ακολουθείται από την τιμή της (εκτός από το -y)
  for (int i = 1; i < argc; i++)
  {
    if (strcmp(argv[i], "-i") == 0)
    {
      inputFile = argv[++i];
    }
    else if (strcmp(argv[i], "-r") == 0)
    {
      relation = argv[++i];
    }
    else if (strcmp(argv[i], "-d") == 0)
    {
      domain = atoi(argv[++i]);
      hasDomain = 1;
    }
    else if (strcmp(argv[i], "-x") == 0)
    {
      indexName = argv[++i];
    }
    else if (strcmp(argv[i], "-o") == 0)
    {
      operation = atoi(argv[++i]);
    }
    else if (strcmp(argv[i], "-v") == 0)
    {
      value = argv[++i];
    }
    else if (strcmp(argv[i], "-y") == 0)
    {
      onlyCount = 1;
    }
  }

  if (relation == NULL)
  {
    fprintf(stderr, "Missing argument -r ralationName\n");
    return EXIT_FAILURE;
  }

  BF_Init(LRU);
  BF_ErrorCode BFError;
  HP_ErrorCode HPError;
  ISAM_ErrorCode ISAMError;
  if (inputFile != NULL)
  {
    char *attrName;
    int attrLen;
    GetDomain(domain, &attrName, &attrLen);

    char isamFile[256];
    snprintf(isamFile, sizeof(isamFile), "%s-%s.isam", relation, attrName);

    HPError = HP_CreateFile(relation);
    int HPFileDesc;
    HPError = HP_OpenFile(relation, &HPFileDesc);

    /* Δημιουργία και άνοιγμα του αρχείου ISAM */
    int indexFileDesc;
    ISAMError = ISAM_CreateIndex(relation, attrName, attrLen);
    if (ISAMError != ISAM_OK)
    {
      ISAM_PrintError(ISAMError);
      return EXIT_FAILURE;
    }
    ISAMError = ISAM_OpenIndexFile(isamFile, &indexFileDesc);
    if (ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_OpenIndexFile");
      return EXIT_FAILURE;
    }
    /* διάβασμα εγγραφών από το input file και εισαγωγή σε HP file και ISAM file */
    FILE *fp = fopen(inputFile, "r");
    if (fp == NULL)
    {
      perror("fopen");
      return EXIT_FAILURE;
    }
    Record record;
    while(fscanf(fp, "%d %24s %19s %d %19s", &record.id, record.firstname, record.lastname, record.lastname, record.city) == 5)
    {
      HPError = HP_InsertEntry(HPFileDesc, record);
      int BlockNum;
      BFError = BF_GetBlockCounter(HPFileDesc, &BlockNum);
      int BlockID = BlockNum - 1;

      void *KeyPointer = GetKeyPointer(&record, domain);
      ISAMError = ISAM_InsertEntry(indexFileDesc, KeyPointer, &BlockID);
      if(ISAMError != ISAM_OK)
      {
        ISAM_PrintError("ISAM_InsertEntry");
        fclose(fp);
        return EXIT_FAILURE;
      }
    }
    fclose(fp);
    ISAMError = ISAM_SortAscending(indexFileDesc);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_SortAscending");
      return EXIT_FAILURE;
    }
    ISAM_CloseIndexFile(indexFileDesc);
    HP_CloseFile(HPFileDesc);
  }
  else
  {
    // ΛΕΙΤΟΥΡΓΙΑ 2: αναζήτηση
    // TODO: αν δεν υπάρχει -x: σειριακή αναζήτηση στο data file
    // TODO: αλλιώς ISAM_OpenIndexFile + βρόχος ISAM_GetNextEntry μέχρι ISAM_EOVAL,
    //       και για κάθε blockid έλεγχος ΟΛΩΝ των εγγραφών του block (HP_GetEntry)
    // TODO: αν onlyCount: τύπωσε μόνο το πλήθος, αλλιώς τις εγγραφές
  }

  // TODO: BF_Close()
  // TODO: τύπωσε σε νέα γραμμή: >> Total I/Os: number
  ISAM_Close();
  BF_Close();
  printf("\n>> Total I/Os: %d", ios);
  return EXIT_SUCCESS;
}