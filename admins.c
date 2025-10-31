#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Admin
{
    int admin_id;
    char username[50];
    char password[20];
    int is_logged_in;
};

int main()
{
    FILE *fp = fopen("admins.dat", "wb");
    if (!fp)
    {
        perror("Error creating admins.dat");
        exit(1);
    }

    struct Admin admins[5] = {
        {1, "anil", "anil123", 0},
        {2, "arun", "arun123", 0},
        {3, "arjun", "arjun123", 0},
        {4, "meena", "meena123", 0},
        {5, "vijay", "vijay123", 0}
    };

    fwrite(admins, sizeof(struct Admin), 5, fp);
    fclose(fp);

    // ✅ Print confirmation
    printf("✅ Admin data successfully written to admins.dat\n");
    printf("--------------------------------------------------\n");
    printf("ID\tUsername\tPassword\tLogged In\n");
    printf("--------------------------------------------------\n");
    for (int i = 0; i < 5; i++)
    {
        printf("%d\t%-10s\t%-10s\t%d\n",
               admins[i].admin_id,
               admins[i].username,
               admins[i].password,
               admins[i].is_logged_in);
    }
    printf("--------------------------------------------------\n");

    return 0;
}
