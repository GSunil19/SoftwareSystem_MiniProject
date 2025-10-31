#include <stdio.h>
#include <string.h>

struct Manager {
    int manager_id;
    char name[50];
    char password[20];
    int is_logged_in;  // 0 = logged out, 1 = logged in
};

int main() {
    FILE *fp = fopen("managers.dat", "wb"); // overwrite old file
    if (!fp) {
        perror("Failed to create managers.dat");
        return 1;
    }

    struct Manager m1 = {3001, "Sunil", "sunil123", 0};
    struct Manager m2 = {3002, "Ravi", "ravi123", 0};
    struct Manager m3 = {3003, "Kiran", "kiran123", 0};
    struct Manager m4 = {3004, "Anita", "anita123", 0};

    fwrite(&m1, sizeof(struct Manager), 1, fp);
    fwrite(&m2, sizeof(struct Manager), 1, fp);
    fwrite(&m3, sizeof(struct Manager), 1, fp);
    fwrite(&m4, sizeof(struct Manager), 1, fp);

    fclose(fp);

    printf("✅ managers.dat created successfully!\n\n");
    printf("📋 Manager Records Created:\n");
    printf("-------------------------------------------\n");
    printf("Mgr ID   Name       Password\n");
    printf("-------------------------------------------\n");
    printf("%d     %-10s %-10s\n", m1.manager_id, m1.name, m1.password);
    printf("%d     %-10s %-10s\n", m2.manager_id, m2.name, m2.password);
    printf("%d     %-10s %-10s\n", m3.manager_id, m3.name, m3.password);
    printf("%d     %-10s %-10s\n", m4.manager_id, m4.name, m4.password);
    printf("-------------------------------------------\n");

    return 0;
}
