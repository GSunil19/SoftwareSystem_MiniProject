#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Account {
    int acc_no;
    char name[50];
    char password[20];
    float balance;
    int active;        // 1 = active, 0 = closed
    int is_logged_in;  // 1 = logged in, 0 = logged out
};

int main() {
    FILE *fp = fopen("accounts.dat", "wb");
    if (!fp) {
        perror("Error creating accounts.dat");
        return 1;
    }

    struct Account accounts[] = {
        {1001, "Alice", "alice123", 5000.0, 1, 0},
        {1002, "Bob", "bob123", 7500.0, 1, 0},
        {1003, "Charlie", "charlie123", 12000.0, 1, 0},
        {1004, "Diana", "diana123", 2500.0, 1, 0},
        {1005, "Evan", "evan123", 9000.0, 1, 0},
        {1006, "Trump", "trump123", 8000.0, 0, 0}
    };

    size_t num_accounts = sizeof(accounts) / sizeof(accounts[0]);

    for (size_t i = 0; i < num_accounts; i++) {
        fwrite(&accounts[i], sizeof(struct Account), 1, fp);
    }

    fclose(fp);

    printf("Dummy customer accounts created successfully!\n\n");
    printf("Account No | Name      | Password   | Balance   | Active | LoggedIn\n");
    printf("-------------------------------------------------------------------\n");
    for (size_t i = 0; i < num_accounts; i++) {
        printf("%-11d %-10s %-10s %-9.2f %-7d %-8d\n",
               accounts[i].acc_no,
               accounts[i].name,
               accounts[i].password,
               accounts[i].balance,
               accounts[i].active,
               accounts[i].is_logged_in);
    }

    printf("\nData stored in 'accounts.dat'\n");
    return 0;
}
