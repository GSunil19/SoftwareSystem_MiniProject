#include <stdio.h>
#include <string.h>

struct Employee {
    int emp_id;
    char name[50];
    char password[20];
    int is_logged_in;  // 0 = logged out, 1 = logged in
};

int main() {
    FILE *fp = fopen("employees.dat", "wb"); // overwrite old file
    if (!fp) {
        perror("Failed to create employees.dat");
        return 1;
    }

    struct Employee e1 = {2001, "Rahul", "rahul123", 0};
    struct Employee e2 = {2002, "Priya", "priya123", 0};
    struct Employee e3 = {2003, "Amit", "amit123", 0};
    struct Employee e4 = {2004, "Neha", "neha123", 0};
    struct Employee e5 = {2005, "Vikram", "vikram123", 0};

    fwrite(&e1, sizeof(struct Employee), 1, fp);
    fwrite(&e2, sizeof(struct Employee), 1, fp);
    fwrite(&e3, sizeof(struct Employee), 1, fp);
    fwrite(&e4, sizeof(struct Employee), 1, fp);
    fwrite(&e5, sizeof(struct Employee), 1, fp);

    fclose(fp);

    printf("employees.dat created successfully!\n\n");
    printf("Employee Records Created:\n");
    printf("-------------------------------------------\n");
    printf("Emp ID   Name       Password\n");
    printf("-------------------------------------------\n");
    printf("%d     %-10s %-10s\n", e1.emp_id, e1.name, e1.password);
    printf("%d     %-10s %-10s\n", e2.emp_id, e2.name, e2.password);
    printf("%d     %-10s %-10s\n", e3.emp_id, e3.name, e3.password);
    printf("%d     %-10s %-10s\n", e4.emp_id, e4.name, e4.password);
    printf("%d     %-10s %-10s\n", e5.emp_id, e5.name, e5.password);
    printf("-------------------------------------------\n");

    return 0;
}
