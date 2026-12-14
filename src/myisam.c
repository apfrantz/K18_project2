// myisam.c -- driver

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bf.h"
#include "record.h"
#include "hp_file.h"
#include "isam_file.h"

/* Αντιστοίχιζει τον κωδικό domain στο όνομα και το μήκος σε Bytes του πεδίου */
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

/* Επιστρέφει δείκτη στο πεδίο-κλειδί της εγγραφής ανάλογα με το επιλεγμένο domain */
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

/* Εντοπίζει το domain από το όνομα του .isam αρχείου, όταν δεν δίνεται -d στην αναζήτηση */
static int InferDomainFromIndexName(const char *indexName){
  if(strstr(indexName, "-firstname.isam") != NULL)
  {
    return 1;
  }
  else if(strstr(indexName, "-lastname.isam") != NULL)
  {
    return 2;
  }
  else if(strstr(indexName, "-postcode.isam") != NULL)
  {
    return 3;
  }
  else if(strstr(indexName, "-city.isam") != NULL)
  {
    return 4;
  }
  return 0;
}

/* Ελέγχει αν μια εγγραφή του heap file ικανοποιεί τη συνθήκη (domain <operation> value) */
static int MatchesCondition(const Record *record, int domain, int operation, int intValue, const char *strValue){
  int Compare = 0;
  if(domain == 0)
  {
    Compare = (record -> id > intValue) - (record -> id < intValue);
  }
  else if(domain == 1)
  {
    Compare = strncmp(record -> firstname, strValue, 25);
  }
  else if(domain == 2)
  {
    Compare = strncmp(record -> lastname, strValue, 20);
  }
  else if(domain == 3)
  {
    Compare = (record -> postcode > intValue) - (record -> postcode < intValue);
  }
  else if(domain == 4)
  {
    Compare = strncmp(record -> city, strValue, 20);
  }
  if(operation == EQUAL)
  {
    return Compare == 0;
  }
  else if(operation == LESS_THAN)
  {
    return Compare < 0;
  }
  else if(operation == GREATER_THAN)
  {
    return Compare > 0;
  }
  return 0;
}

int main(int argc, char *argv[])
{
  char *inputFile = NULL; // -i: αρχείο εισόδου κειμένου
  char *relation = NULL;  // -r: όνομα αρχείου δεδομένων (hep file)
  char *indexName = NULL; // -x: όνομα αρχείου ευρετηρίου .isam
  char *value = NULL;     // -v: τιμή αναζήτησης
  int domain = 0;         // -d: domain ευρετηρίου (default 0 = id)
  int hasDomain = 0;
  int operation = 1;      // -o: τελεστής σύγκρισης (default 1 = EQUAL)
  int onlyCount = 0;      // -y: εκτύπωση μόνο του πλήθους αποτελεσμάτων

  // διάβασμα των ορισμάτων: κάθε σημαία ακολουθείται από την τιμή της (εκτός από το -y)
  for(int i = 1; i < argc; i++)
  {
    if(strcmp(argv[i], "-i") == 0 && i + 1 < argc)
    {
      inputFile = argv[++i];
    }
    else if(strcmp(argv[i], "-r") == 0 && i + 1 < argc)
    {
      relation = argv[++i];
    }
    else if(strcmp(argv[i], "-d") == 0 && i + 1 < argc)
    {
      domain = atoi(argv[++i]);
      hasDomain = 1;
    }
    else if(strcmp(argv[i], "-x") == 0 && i + 1 < argc)
    {
      indexName = argv[++i];
    }
    else if(strcmp(argv[i], "-o") == 0 && i + 1 < argc)
    {
      operation = atoi(argv[++i]);
    }
    else if(strcmp(argv[i], "-v") == 0 && i + 1 < argc)
    {
      value = argv[++i];
    }
    else if(strcmp(argv[i], "-y") == 0)
    {
      onlyCount = 1;
    }
  }

  if(relation == NULL)
  {
    fprintf(stderr, "Missing argument -r ralationName\n");
    return EXIT_FAILURE;
  }

  BF_Init(LRU);
  BF_ErrorCode BFError;
  HP_ErrorCode HPError;
  ISAM_ErrorCode ISAMError;
  /* Δημιουργία heap file και ISAM index από αρχείο εισόδου (-i) */
  if(inputFile != NULL)
  {
    char *attrName;
    int attrLen;
    GetDomain(domain, &attrName, &attrLen);

    char isamFile[256];
    snprintf(isamFile, sizeof(isamFile), "%s-%s.isam", relation, attrName);
    /* Δημιουργία και άνοιγμα του αρχείου σωρού */
    HPError = HP_CreateFile(relation);
    if(HPError != HP_OK)
    {
      fprintf(stderr, "HP_CreateFile failed\n");
      return EXIT_FAILURE;
    }
    int HPFileDesc;
    HPError = HP_OpenFile(relation, &HPFileDesc);
    if(HPError != HP_OK)
    {
      fprintf(stderr, "HP_OpenFile failed\n");
      return EXIT_FAILURE;
    }

    /* Δημιουργία και άνοιγμα του αρχείου ISAM */
    int indexFileDesc;
    ISAMError = ISAM_CreateIndex(relation, attrName, attrLen);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_CreateIndex");
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    ISAMError = ISAM_OpenIndexFile(isamFile, &indexFileDesc);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_OpenIndexFile");
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    /* διάβασμα εγγραφών από το input file και εισαγωγή σε HP file και ISAM file */
    FILE *fp = fopen(inputFile, "r");
    if(fp == NULL)
    {
      perror("fopen");
      ISAM_CloseIndexFile(indexFileDesc);
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    Record record;
    memset(&record, 0, sizeof(Record));
    while(memset(&record, 0, sizeof(Record)), fscanf(fp, "%d, %24[^,], %19[^,], %d, %19[^,\r\n]", &record.id, record.firstname, record.lastname, &record.postcode, record.city) == 5)
    {
      HPError = HP_InsertEntry(HPFileDesc, record);
      if(HPError != HP_OK)
      {
        fprintf(stderr, "HP_InsertEntry failed\n");
        fclose(fp);
        ISAM_CloseIndexFile(indexFileDesc);
        HP_CloseFile(HPFileDesc);
        return EXIT_FAILURE;
      }
      /* η εγγραφή μπήκε στο τελευταίο μπλοκ του αρχείο σωρού */
      int BlockNum;
      BFError = BF_GetBlockCounter(HPFileDesc, &BlockNum);
      if(BFError != BF_OK)
      {
        BF_PrintError(BFError);
        fclose(fp);
        ISAM_CloseIndexFile(indexFileDesc);
        HP_CloseFile(HPFileDesc);
        return EXIT_FAILURE;
      }
      int BlockID = BlockNum - 1;

      void *KeyPointer = GetKeyPointer(&record, domain);
      ISAMError = ISAM_InsertEntry(indexFileDesc, KeyPointer, &BlockID);
      if(ISAMError != ISAM_OK)
      {
        ISAM_PrintError("ISAM_InsertEntry");
        fclose(fp);
        ISAM_CloseIndexFile(indexFileDesc);
        HP_CloseFile(HPFileDesc);
        return EXIT_FAILURE;
      }
    }
    fclose(fp);
    /* Ταξινόμηση 1ου επιπέδου και κατασκευή 2ου επιπέδου */
    ISAMError = ISAM_SortAscending(indexFileDesc);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_SortAscending");
      ISAM_CloseIndexFile(indexFileDesc);
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    ISAM_CloseIndexFile(indexFileDesc);
    HP_CloseFile(HPFileDesc);
  }
  /* Κατασκευή νέου ISAM index πάνω σε υπάρχον heap file (χωρίς -i και -v) */
  else if(value == NULL && indexName == NULL)
  {
    char *attrName;
    int attrLen;
    GetDomain(domain, &attrName, &attrLen);

    char isamFile[256];
    snprintf(isamFile, sizeof(isamFile), "%s-%s.isam", relation, attrName);

    int HPFileDesc;
    HPError = HP_OpenFile(relation, &HPFileDesc);
    if(HPError != HP_OK)
    {
      fprintf(stderr, "HP_OpenFile failed\n");
      return EXIT_FAILURE;
    }

    /* Δημιουργία και άνοιγμα του αρχείου ISAM */
    int indexFileDesc;
    ISAMError = ISAM_CreateIndex(relation, attrName, attrLen);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_CreateIndex");
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    ISAMError = ISAM_OpenIndexFile(isamFile, &indexFileDesc);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_OpenIndexFile");
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    /* Σάρωση όλων των data blocks του HP και εισαγωγή στο ευρετήριο */
    int NumberOfBlocks = 0;
    BFError = BF_GetBlockCounter(HPFileDesc, &NumberOfBlocks);
    if(BFError != BF_OK)
    {
      BF_PrintError(BFError);
      ISAM_CloseIndexFile(indexFileDesc);
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    for(int BlockID = 1; BlockID < NumberOfBlocks; BlockID++)
    {
      Record record;
      int Position = 0;
      while(HP_GetEntry(HPFileDesc, BlockID, Position, &record) == HP_OK)
      {
        void *KeyPointer = GetKeyPointer(&record, domain);
        ISAMError = ISAM_InsertEntry(indexFileDesc, KeyPointer, &BlockID);
        if(ISAMError != ISAM_OK)
        {
          ISAM_PrintError("ISAM_InsertEntry");
          ISAM_CloseIndexFile(indexFileDesc);
          HP_CloseFile(HPFileDesc);
          return EXIT_FAILURE;
        }
        Position++;
      }
    }
    ISAMError = ISAM_SortAscending(indexFileDesc);
    if(ISAMError != ISAM_OK)
    {
      ISAM_PrintError("ISAM_SortAscending");
      ISAM_CloseIndexFile(indexFileDesc);
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }
    ISAM_CloseIndexFile(indexFileDesc);
    HP_CloseFile(HPFileDesc);
  }
  /* Αναζήτηση εγγραφών (-v) σειριακά στο HP ή μέσω ευρετηρίου (-x) */
  else
  {
    if(value == NULL)
    {
      fprintf(stderr, "Missing argument -v value\n");
      return EXIT_FAILURE;
    }

    int HPFileDesc;
    HPError = HP_OpenFile(relation, &HPFileDesc);
    if(HPError != HP_OK)
    {
      fprintf(stderr, "HP_OpenFile failed\n");
      return EXIT_FAILURE;
    }

    int NumberOfBlocks = 0;
    BFError = BF_GetBlockCounter(HPFileDesc, &NumberOfBlocks);
    if(BFError != BF_OK)
    {
      BF_PrintError(BFError);
      HP_CloseFile(HPFileDesc);
      return EXIT_FAILURE;
    }

    int SearchDomain = hasDomain? domain: (indexName != NULL? InferDomainFromIndexName(indexName): 0);
    int intValue = (SearchDomain == 0 || SearchDomain == 3)? atoi(value): 0;
    void *SearchKey = (SearchDomain == 0 || SearchDomain == 3)? (void*)&intValue: (void*)value;

    int MatchesCount = 0;

    /* Χωρίς το όρισμα -x: σειριακή σάρωση ολόκληρου του heap file */
    if(indexName == NULL)
    {
      for(int BlockID = 1; BlockID < NumberOfBlocks; BlockID++)
      {
        Record record;
        int Position = 0;
        while(HP_GetEntry(HPFileDesc, BlockID, Position, &record) == HP_OK)
        {
          if(MatchesCondition(&record, SearchDomain, operation, intValue, value))
          {
            MatchesCount++;
            if(!onlyCount)
            {
              printRecord(record);
            }
          }
          Position++;
        }
      }
    }
    /* Με το όρισμα -x, αναζήτηση μέσω ISAM index */
    else
    {
      int indexFileDesc;
      ISAMError = ISAM_OpenIndexFile(indexName, &indexFileDesc);
      if(ISAMError != ISAM_OK)
      {
        ISAM_PrintError("ISAM_OpenIndexFile");
        HP_CloseFile(HPFileDesc);
        return EXIT_FAILURE;
      }
      /* Πίνακας Visited ώστε σε LESS_THAN / GREATER_THAN να μην διαβάζουμε το ίδιο HP_Block για δεύτερη φορά */
      int VisitedSize = (NumberOfBlocks > 0)? NumberOfBlocks: 1;
      unsigned char Visited[VisitedSize];
      memset(Visited, 0, sizeof(Visited));
      int BlockID;
      while((ISAMError = ISAM_GetNextEntry(indexFileDesc, SearchKey, operation, &BlockID)) == ISAM_OK)
      {
        if(BlockID > 0 && BlockID < NumberOfBlocks && Visited[BlockID] == 0)
        {
          Visited[BlockID] = 1;
          Record record;
          int Position = 0;
          /* Ελέγχουμε κάθε εγγραφή του block, καθώς το block περιέχει και άσχετες εγγραφές */
          while(HP_GetEntry(HPFileDesc, BlockID, Position, &record) == HP_OK)
          {
            if(MatchesCondition(&record, SearchDomain, operation, intValue, value))
            {
              MatchesCount++;
              if(!onlyCount)
              {
                printRecord(record);
              }
            }
            Position++;
          }
        }
      }
      if(ISAMError != ISAM_EOVAL)
      {
        ISAM_PrintError("ISAM_GetNextEntry");
        ISAM_CloseIndexFile(indexFileDesc);
        HP_CloseFile(HPFileDesc);
        return EXIT_FAILURE;
      }
      ISAM_CloseIndexFile(indexFileDesc);
    }
    if(onlyCount)
    {
      printf("%d\n", MatchesCount);
    }
    HP_CloseFile(HPFileDesc);
  }
  /* Κλείσιμο επιπέδων και εκτύπωση συνολικών προσπελάσεων μπλοκ */
  ISAM_Close();
  BF_Close();
  printf("\n>> Total I/Os: %d\n", TotalIOS);
  return EXIT_SUCCESS;
}