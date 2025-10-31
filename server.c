#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <signal.h>

#define PORT 5000
#define MAX 1024

struct Account
{
    int acc_no;
    char name[50];
    char password[20];
    float balance;
    int active;
    int is_logged_in; // 0 = logged out, 1 = logged in
};

struct Transaction
{
    int acc_no;
    char type[20];
    float amount;
    char date[30];
    int target_acc;
};

struct Employee
{
    int emp_id;
    char name[50];
    char password[20];
    int is_logged_in;
};

struct Manager
{
    int manager_id;
    char name[50];
    char password[20];
    int is_logged_in;
};

struct Loan
{
    int loan_id;         // unique loan number (e.g., 5001, 5002...)
    int acc_no;          // customer account number
    float amount;        // requested loan amount
    int assigned_emp_id; // which employee handles it (-1 if unassigned)
    char status[20];     // "Pending", "Assigned", "Approved", "Rejected"
};

struct Admin
{
    int admin_id;
    char username[50];
    char password[20];
    int is_logged_in;
};

pthread_mutex_t lock;
int server_fd;                            // global server socket
volatile sig_atomic_t server_running = 1; // flag for shutdown

// ========================= Utility: Log Transaction =========================
void log_transaction(int acc_no, const char *type, float amount, int target_acc)
{
    FILE *fp = fopen("transactions.dat", "ab");
    if (!fp)
        return;

    struct Transaction t;
    t.acc_no = acc_no;
    t.amount = amount;
    t.target_acc = target_acc;
    strcpy(t.type, type);

    time_t now = time(NULL);
    strftime(t.date, sizeof(t.date), "%Y-%m-%d %H:%M:%S", localtime(&now));

    fwrite(&t, sizeof(t), 1, fp);
    fclose(fp);
}

void trim_newline(char *str)
{
    size_t len = strlen(str);
    if (len > 0 && (str[len - 1] == '\n' || str[len - 1] == '\r'))
    {
        str[len - 1] = '\0';
    }
}

// ========================= Forward Declarations =========================
void *handle_client(void *arg);
void process_command(int client_sock, char *cmd, int *logged_in_acc_no, int *logged_in_role);
int login(int client_sock, int acc_no, char *pass);
void logout(int acc_no);
void view_balance(int client_sock, int acc_no);
void deposit(int client_sock, int acc_no, float amount);
void withdraw(int client_sock, int acc_no, float amount);
void transfer(int client_sock, int from_acc, int to_acc, float amount);
void apply_loan(int client_sock, int acc_no, float amount);
void change_password(int client_sock, int acc_no, char *newpass);
void add_feedback(int client_sock, int acc_no, char *feedback);
void view_history(int client_sock, int acc_no);
int employee_login(int client_sock, int emp_id, char *pass);
void employee_logout(int emp_id);
int add_customer(int client_sock, int acc_no, const char *name, const char *password);
int modify_customer(int client_sock, int acc_no, const char *new_name, const char *new_pass);
void view_assigned_loans(int client_sock, int emp_id);
void view_customer_transactions(int client_sock, const char *acc_no);
void update_loan_status(int client_sock, int loan_id, int emp_id, const char *action);
int update_employee_password(int client_sock, int emp_id, const char *new_pass);
int manager_login(int client_sock, int manager_id, char *pass);
void manager_logout(int manager_id);
void view_all_loans(int client_sock);
void change_manager_password(int client_sock, int manager_id, const char *new_pass);
void assign_loan_to_employee(int client_sock, int loan_id, int emp_id);
void view_all_feedback(int client_sock);
int admin_login(int client_sock, int admin_id, const char *password);
void handle_add_employee(int client_sock, int emp_id, const char *name, const char *password);
int modify_employee(int client_sock, int emp_id, const char *new_name, const char *new_pass);
int change_password_admin(int client_sock, int acc_no, const char *new_pass);
int demote_manager(int mgr_id);
int promote_employee(int emp_id);
void administrator_logout(int admin_id);

// ========================= Client Thread =========================
void *handle_client(void *arg)
{
    int client_sock = (intptr_t)arg; // socket descriptor for the client
    char buffer[MAX];
    int bytes_read;

    // Track current user session

    int logged_in_id = -1;  // account_no / emp_id / manager_id / administrator id
    int logged_in_role = 0; // 0=none, 1=customer, 2=employee, 3=manager , 4 = administrator

    printf("✅ Client connected (sock=%d)\n", client_sock);
    fflush(stdout);

    // --- Read commands from client ---
    while ((bytes_read = read(client_sock, buffer, sizeof(buffer) - 1)) > 0)
    {
        buffer[bytes_read] = '\0';
        printf("📩 From client (sock=%d): %s\n", client_sock, buffer);
        fflush(stdout);

        // Process each command (will modify logged_in_id and logged_in_role)
        process_command(client_sock, buffer, &logged_in_id, &logged_in_role);
    }

    // --- Auto logout on disconnection or Ctrl+Z ---
    if (logged_in_id != -1)
    {
        pthread_mutex_lock(&lock);

        if (logged_in_role == 1)
        {
            logout(logged_in_id); // customer logout
            printf("👋 Customer %d auto-logged out (sock=%d)\n", logged_in_id, client_sock);
        }
        else if (logged_in_role == 2)
        {
            employee_logout(logged_in_id); // employee logout
            printf("👋 Employee %d auto-logged out (sock=%d)\n", logged_in_id, client_sock);
        }
        else if (logged_in_role == 3)
        {
            manager_logout(logged_in_id);
            printf("👋 Manager %d auto-logged out (sock=%d)\n", logged_in_id, client_sock);
        }
        else if (logged_in_role == 4)
        {
            manager_logout(logged_in_id);
            printf("👋 Administrator %d auto-logged out (sock=%d)\n", logged_in_id, client_sock);
        }
        pthread_mutex_unlock(&lock);
    }

    // --- Close connection ---
    close(client_sock);
    printf("❌ Client disconnected (sock=%d)\n", client_sock);
    fflush(stdout);
    return NULL;
}

// ========================= Command Handler =========================
void process_command(int client_sock, char *cmd, int *logged_in_acc_no, int *logged_in_role)
{
    float amt;
    int acc2;

    // ---- LOGOUT ----
    if (strncmp(cmd, "LOGOUT", 6) == 0)
    {
        if (*logged_in_acc_no == -1)
        {
            write(client_sock, "ERR No account logged in\n", 26);
            return;
        }

        pthread_mutex_lock(&lock);
        if (*logged_in_role == 1)
            logout(*logged_in_acc_no);
        else if (*logged_in_role == 2)
            employee_logout(*logged_in_acc_no);
        else if (*logged_in_role == 3)
            manager_logout(*logged_in_acc_no);
        else if (*logged_in_role == 4)
            administrator_logout(*logged_in_acc_no);
        pthread_mutex_unlock(&lock);

        *logged_in_acc_no = -1;
        *logged_in_role = 0;

        write(client_sock, "OK Logged out successfully\n", 28);
        return;
    }

    // ---- CUSTOMER LOGIN ----
    if (strncmp(cmd, "LOGINC", 6) == 0)
    {
        int acc_no;
        char pass[20];
        if (*logged_in_acc_no != -1)
        {
            write(client_sock, "ERR Already logged in\n", 23);
            return;
        }

        if (sscanf(cmd, "%*s %d %s", &acc_no, pass) == 2)
        {
            pthread_mutex_lock(&lock);
            int result = login(client_sock, acc_no, pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
            {
                *logged_in_acc_no = acc_no;
                *logged_in_role = 1; // ✅ Customer
                write(client_sock, "OK Customer login successful\n", 30);
            }
            else if (result == -1)
            {
                write(client_sock, "ERR Invalid credentials\n", 25);
            }
            else if (result == -2)
            {
                write(client_sock, "ERR Customer already logged in elsewhere\n", 42);
            }
        }
        else
        {
            write(client_sock, "ERR Invalid LOGIN format\n", 26);
        }
        return;
    }

    // ---- EMPLOYEE LOGIN ----
    if (strncmp(cmd, "LOGINE", 6) == 0)
    {
        int emp_id;
        char pass[20];
        if (*logged_in_acc_no != -1)
        {
            write(client_sock, "ERR Already logged in\n", 23);
            return;
        }

        if (sscanf(cmd, "%*s %d %s", &emp_id, pass) == 2)
        {
            pthread_mutex_lock(&lock);
            int result = employee_login(client_sock, emp_id, pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
            {
                *logged_in_acc_no = emp_id;
                *logged_in_role = 2; // ✅ Employee
                write(client_sock, "OK Employee login successful\n", 30);
            }
            else if (result == -1)
            {
                write(client_sock, "ERR Invalid employee credentials\n", 34);
            }
            else if (result == -2)
            {
                write(client_sock, "ERR Employee already logged in elsewhere\n", 42);
            }
        }
        else
        {
            write(client_sock, "ERR Invalid EMPLOGIN format\n", 29);
        }
        return;
    }

    // ---- MANAGER LOGIN ----
    if (strncmp(cmd, "LOGMAN", 6) == 0)
    {
        int manager_id;
        char pass[20];

        if (*logged_in_acc_no != -1)
        {
            write(client_sock, "ERR Already logged in\n", 23);
            return;
        }

        if (sscanf(cmd, "%*s %d %s", &manager_id, pass) == 2)
        {
            pthread_mutex_lock(&lock);
            int result = manager_login(client_sock, manager_id, pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
            {
                *logged_in_acc_no = manager_id;
                *logged_in_role = 3; // ✅ Manager
                write(client_sock, "OK Manager login successful\n", 29);
            }
            else if (result == -1)
                write(client_sock, "ERR Invalid credentials\n", 24);
            else if (result == -2)
                write(client_sock, "ERR Manager already logged in elsewhere\n", 41);
        }
        else
            write(client_sock, "ERR Invalid LOGIN format\n", 25);

        return;
    }

    // ---- ADMIN LOGIN ----
    if (strncmp(cmd, "LOGIN_ADMIN", 11) == 0)
    {
        int admin_id;
        char pass[20];

        if (*logged_in_acc_no != -1)
        {
            write(client_sock, "ERR Already logged in\n", 23);
            return;
        }

        if (sscanf(cmd, "%*s %d %s", &admin_id, pass) == 2)
        {
            pthread_mutex_lock(&lock);
            int result = admin_login(client_sock, admin_id, pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
            {
                *logged_in_acc_no = admin_id;
                *logged_in_role = 4; // ✅ Administrator role
                write(client_sock, "OK Administrator login successful\n", 35);
            }
            else if (result == -1)
            {
                write(client_sock, "ERR Invalid credentials\n", 25);
            }
            else if (result == -2)
            {
                write(client_sock, "ERR Admin already logged in elsewhere\n", 39);
            }
        }
        else
        {
            write(client_sock, "ERR Invalid LOGIN_ADMIN format\n", 32);
        }
        return;
    }

    // ---- MODIFY CUSTOMER ----
    if (strncmp(cmd, "MOD_CUST", 8) == 0)
    {
        int acc_no = -1;
        char new_name[50] = "";
        char new_pass[20] = "";

        printf("🟢 Received command: [%s]\n", cmd);

        // Tokenize safely
        char *token = strtok(cmd, " ");
        token = strtok(NULL, " "); // skip MOD_CUST
        if (!token)
        {
            write(client_sock, "ERR Missing account number\n", 28);
            return;
        }
        acc_no = atoi(token);

        token = strtok(NULL, " "); // new name
        if (token && strcmp(token, "-") != 0)
            strncpy(new_name, token, sizeof(new_name) - 1);

        token = strtok(NULL, " "); // new password
        if (token && strcmp(token, "-") != 0)
            strncpy(new_pass, token, sizeof(new_pass) - 1);

        // Lock and modify
        pthread_mutex_lock(&lock);
        int result = modify_customer(client_sock, acc_no, new_name, new_pass);
        pthread_mutex_unlock(&lock);

        if (result == 1)
        {
            write(client_sock, "OK Customer modified successfully\n", 34);
        }
        else if (result == 0)
        {
            // modify_customer already wrote an error message
        }

        return;
    }

    // ---- CUSTOMER COMMANDS ----
    if (*logged_in_role == 1)
    {
        if (strncmp(cmd, "BALANCE", 7) == 0)
            view_balance(client_sock, *logged_in_acc_no);

        else if (strncmp(cmd, "DEPOSIT", 7) == 0)
        {
            int acc_no;
            float amt;
            if (sscanf(cmd, "%*s %d %f", &acc_no, &amt) == 2)
                deposit(client_sock, acc_no, amt);
            else
                write(client_sock, "ERR Invalid DEPOSIT format\n", 28);
        }

        else if (strncmp(cmd, "WITHDRAW", 8) == 0)
        {
            int acc_no;
            float amt;
            if (sscanf(cmd, "%*s %d %f", &acc_no, &amt) == 2)
                withdraw(client_sock, acc_no, amt);
            else
                write(client_sock, "ERR Invalid WITHDRAW format\n", 29);
        }

        else if (strncmp(cmd, "TRANSFER", 8) == 0)
        {
            int from_acc, to_acc;
            float amt;
            if (sscanf(cmd, "%*s %d %d %f", &from_acc, &to_acc, &amt) == 3)
                transfer(client_sock, from_acc, to_acc, amt);
            else
                write(client_sock, "ERR Invalid TRANSFER format\n", 29);
        }

        else if (strncmp(cmd, "LOAN", 4) == 0)
        {
            int acc_no;
            float amt;
            if (sscanf(cmd, "%*s %d %f", &acc_no, &amt) == 2)
                apply_loan(client_sock, acc_no, amt);
            else
                write(client_sock, "ERR Invalid LOAN format\n", 25);
        }

        else if (strncmp(cmd, "CHPASS", 6) == 0)
        {
            int acc_no;
            char newpass[50];
            if (sscanf(cmd, "%*s %d %s", &acc_no, newpass) == 2)
                change_password(client_sock, acc_no, newpass);
            else
                write(client_sock, "ERR Invalid CHPASS format\n", 27);
        }

        else if (strncmp(cmd, "FEEDBACK", 8) == 0)
        {
            int acc_no;
            char feedback[200];
            if (sscanf(cmd, "%*s %d %[^\n]", &acc_no, feedback) == 2)
                add_feedback(client_sock, acc_no, feedback);
            else
                write(client_sock, "ERR Invalid FEEDBACK format\n", 29);
        }

        else if (strncmp(cmd, "HISTORY", 7) == 0)
        {
            int acc_no;
            if (sscanf(cmd, "%*s %d", &acc_no) == 1)
                view_history(client_sock, acc_no);
            else
                write(client_sock, "ERR Invalid HISTORY format\n", 28);
        }

        else
            write(client_sock, "ERR Unknown Customer Command\n", 30);
    }

    // ---- EMPLOYEE COMMANDS ----
    else if (*logged_in_role == 2)
    {
        // ---- EMPLOYEE ADD CUSTOMER ----
        if (strncmp(cmd, "ADD_CUST", 8) == 0)
        {
            if (*logged_in_acc_no == -1 || *logged_in_role != 2)
            {
                write(client_sock, "ERR Only employees can add customers\n", 38);
                return;
            }

            int acc_no;
            char name[50], pass[20];

            if (sscanf(cmd, "%*s %d %s %s", &acc_no, name, pass) == 3)
            {
                add_customer(client_sock, acc_no, name, pass);
            }
            else
            {
                write(client_sock, "ERR Invalid ADD_CUST format\n", 29);
            }
            return;
        }

        else if (strncmp(cmd, "VIEW_LOANS_EMP", 14) == 0)
        {
            view_assigned_loans(client_sock, *logged_in_acc_no);
            return;
        }

        // view transactions
        else if (strncmp(cmd, "VIEW_TXNS", 9) == 0)
        {
            char acc_no[10];
            if (sscanf(cmd + 10, "%s", acc_no) == 1)
            {
                view_customer_transactions(client_sock, acc_no);
            }
            else
            {
                write(client_sock, "ERR Invalid VIEW_TXNS format\n", 30);
            }
        }
        // ---- UPDATE LOAN (Employee Approve/Reject) ----
        else if (strncmp(cmd, "UPDATE_LOAN", 11) == 0)
        {
            int loan_id;
            char action[20];
            if (sscanf(cmd, "%*s %d %s", &loan_id, action) == 2)
            {
                update_loan_status(client_sock, loan_id, *logged_in_acc_no, action);
            }
            else
            {
                write(client_sock, "ERR Invalid UPDATE_LOAN format\n", 32);
            }
            return;
        }

        else if (strncmp(cmd, "EMPCHPASS", 9) == 0)
        {
            int emp_id;
            char new_pass[20];

            if (sscanf(cmd, "%*s %d %s", &emp_id, new_pass) == 2)
            {
                pthread_mutex_lock(&lock);
                int result = update_employee_password(client_sock, emp_id, new_pass);
                pthread_mutex_unlock(&lock);

                if (result == 1)
                {
                    write(client_sock, "OK Employee password updated successfully\n", 42);
                }
                else
                {
                    write(client_sock, "ERR Employee not found\n", 24);
                }
            }
            else
            {
                write(client_sock, "ERR Invalid EMPCHPASS format\n", 30);
            }
            return;
        }
        else if (strncmp(cmd, "LOGOUT_EMP", 10) == 0)
        {
            int emp_id;
            if (sscanf(cmd, "%*s %d", &emp_id) == 1)
            {
                printf("👋 Received logout request for Employee ID: %d\n", emp_id);

                employee_logout(emp_id);

                // Reset session state
                *logged_in_acc_no = -1;
                *logged_in_role = -1;

                write(client_sock, "OK Employee logged out successfully\n", 37);
            }
            else
            {
                write(client_sock, "ERR Invalid LOGOUT_EMP format\n", 30);
            }

            return;
        }
    }

    // ---- MANAGER COMMANDS ----
    else if (*logged_in_role == 3)
    {
        // ---- ACTIVATE CUSTOMER ----
        if (strncmp(cmd, "ACTIVATE", 8) == 0)
        {
            int acc_no;
            if (sscanf(cmd, "%*s %d", &acc_no) != 1)
            {
                write(client_sock, "ERR Invalid ACTIVATE format\n", 29);
                return;
            }

            pthread_mutex_lock(&lock);
            FILE *fp = fopen("accounts.dat", "r+b");
            if (!fp)
            {
                pthread_mutex_unlock(&lock);
                write(client_sock, "ERR Cannot open accounts file\n", 31);
                return;
            }

            struct Account acc;
            int found = 0;

            while (fread(&acc, sizeof(acc), 1, fp) == 1)
            {
                if (acc.acc_no == acc_no)
                {
                    found = 1;
                    if (acc.active == 1)
                    {
                        write(client_sock, "ERR Account already active\n", 28);
                        fclose(fp);
                        pthread_mutex_unlock(&lock);
                        return;
                    }

                    acc.active = 1;
                    fseek(fp, -sizeof(acc), SEEK_CUR);
                    fwrite(&acc, sizeof(acc), 1, fp);
                    fflush(fp);
                    fclose(fp);
                    pthread_mutex_unlock(&lock);

                    printf("✅ Account %d activated successfully.\n", acc_no);
                    write(client_sock, "OK Account activated successfully\n", 34);
                    return;
                }
            }

            fclose(fp);
            pthread_mutex_unlock(&lock);
            write(client_sock, "ERR Account not found\n", 23);
            return;
        }

        // ---- DEACTIVATE CUSTOMER ----
        else if (strncmp(cmd, "DEACTIVATE", 10) == 0)
        {
            int acc_no;
            if (sscanf(cmd, "%*s %d", &acc_no) != 1)
            {
                write(client_sock, "ERR Invalid DEACTIVATE format\n", 31);
                return;
            }

            pthread_mutex_lock(&lock);
            FILE *fp = fopen("accounts.dat", "r+b");
            if (!fp)
            {
                pthread_mutex_unlock(&lock);
                write(client_sock, "ERR Cannot open accounts file\n", 31);
                return;
            }

            struct Account acc;
            int found = 0;

            while (fread(&acc, sizeof(acc), 1, fp) == 1)
            {
                if (acc.acc_no == acc_no)
                {
                    found = 1;
                    if (acc.active == 0)
                    {
                        write(client_sock, "ERR Account already deactivated\n", 33);
                        fclose(fp);
                        pthread_mutex_unlock(&lock);
                        return;
                    }

                    acc.active = 0;
                    fseek(fp, -sizeof(acc), SEEK_CUR);
                    fwrite(&acc, sizeof(acc), 1, fp);
                    fflush(fp);
                    fclose(fp);
                    pthread_mutex_unlock(&lock);

                    printf("🚫 Account %d deactivated successfully.\n", acc_no);
                    write(client_sock, "OK Account deactivated successfully\n", 36);
                    return;
                }
            }

            fclose(fp);
            pthread_mutex_unlock(&lock);
            write(client_sock, "ERR Account not found\n", 23);
            return;
        }

        // view_loans
        else if (strncmp(cmd, "VIEW_LOANS", 10) == 0)
        {
            view_all_loans(client_sock);
            return;
        }
        // change password
        else if (strncmp(cmd, "MANCHPASS", 9) == 0)
        {
            int manager_id;
            char new_pass[20];

            if (sscanf(cmd + 10, "%d %s", &manager_id, new_pass) == 2)
            {
                change_manager_password(client_sock, manager_id, new_pass);
            }
            else
            {
                write(client_sock, "ERR Invalid MANCHPASS format\n", 30);
            }
        }
        // ---- ASSIGN LOAN TO EMPLOYEE ----
        else if (strncmp(cmd, "ASSIGN_LOAN", 11) == 0)
        {
            int loan_id, emp_id;
            if (sscanf(cmd, "%*s %d %d", &loan_id, &emp_id) == 2)
            {
                assign_loan_to_employee(client_sock, loan_id, emp_id);
            }
            else
            {
                write(client_sock, "ERR Invalid ASSIGN_LOAN format\n", 32);
            }
            return;
        }
        else if (strncmp(cmd, "VIEW_FEEDBACK", 13) == 0)
        {
            view_all_feedback(client_sock);
        }
    }
    else if (*logged_in_role == 4)
    {
        if (strncmp(cmd, "LOGOUT_ADMIN", 12) == 0)
        {
            int admin_id;
            if (sscanf(cmd, "%*s %d", &admin_id) == 1)
            {
                printf("👋 Received logout request for Administrator ID: %d\n", admin_id);

                administrator_logout(admin_id);

                // Reset session state
                *logged_in_acc_no = -1;
                *logged_in_role = -1;

                write(client_sock, "OK Administrator logged out successfully\n", 41);
            }
            else
            {
                write(client_sock, "ERR Invalid LOGOUT_ADMIN format\n", 33);
            }

            return;
        }
        // add new employee
        else if (strncmp(cmd, "ADD_EMP", 7) == 0)
        {
            int emp_id;
            char name[50], pass[20];

            if (sscanf(cmd + 8, "%d %s %s", &emp_id, name, pass) == 3)
            {
                handle_add_employee(client_sock, emp_id, name, pass);
            }
            else
            {
                write(client_sock, "ERR Invalid ADD_EMP format\n", 28);
            }
        }

        // manage roles
        else if (strncmp(cmd, "MAKE_ROLES", 10) == 0)
        {
            char action[10];
            int id;

            if (sscanf(cmd, "%*s %s %d", action, &id) != 2)
            {
                write(client_sock, "ERR Invalid format. Use: MANAGE_ROLE <promote/demote> <id>\n", 60);
                return;
            }
            pthread_mutex_lock(&lock); // prevent file access conflicts

            if (strcmp(action, "promote") == 0)
            {
                if (promote_employee(id))
                    write(client_sock, "OK Employee promoted to Manager\n", 33);
                else
                    write(client_sock, "ERR Employee not found\n", 24);
            }
            else if (strcmp(action, "demote") == 0)
            {
                if (demote_manager(id))
                    write(client_sock, "OK Manager demoted to Employee\n", 32);
                else
                    write(client_sock, "ERR Manager not found\n", 23);
            }
            else
            {
                write(client_sock, "ERR Invalid action\n", 20);
            }

            pthread_mutex_unlock(&lock);
        }

        // ---- MODIFY EMPLOYEE ----
        else if (strncmp(cmd, "MOD_EMP", 7) == 0)
        {
            int emp_id = -1;
            char new_name[50] = "";
            char new_pass[20] = "";

            printf("🟢 Received command: [%s]\n", cmd);

            // Tokenize safely
            char *token = strtok(cmd, " ");
            token = strtok(NULL, " "); // skip MOD_EMP
            if (!token)
            {
                write(client_sock, "ERR Missing employee ID\n", 25);
                return;
            }
            emp_id = atoi(token);

            token = strtok(NULL, " "); // new name
            if (token && strcmp(token, "-") != 0)
                strncpy(new_name, token, sizeof(new_name) - 1);

            token = strtok(NULL, " "); // new password
            if (token && strcmp(token, "-") != 0)
                strncpy(new_pass, token, sizeof(new_pass) - 1);

            // Lock and modify
            pthread_mutex_lock(&lock);
            int result = modify_employee(client_sock, emp_id, new_name, new_pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
            {
                write(client_sock, "OK Employee modified successfully\n", 34);
            }
            else if (result == 0)
            {
                // modify_employee already wrote an error message
            }

            return;
        }
        // ---- CHANGE PASSWORD ----
        else if (strncmp(cmd, "CHANGE_PASS", 11) == 0)
        {
            int acc_no = -1;
            char new_pass[20] = "";

            printf("🟢 Received command: [%s]\n", cmd);

            if (sscanf(cmd, "%*s %d %s", &acc_no, new_pass) != 2)
            {
                write(client_sock, "ERR Invalid CHANGE_PASS format\n", 32);
                return;
            }

            pthread_mutex_lock(&lock);
            int result = change_password_admin(client_sock, acc_no, new_pass);
            pthread_mutex_unlock(&lock);

            if (result == 1)
                write(client_sock, "OK Password changed successfully\n", 33);
            else if (result == 0)
                write(client_sock, "ERR Account not found\n", 23);

            return;
        }
    }

    else
    {
        write(client_sock, "ERR Invalid role\n", 18);
    }
}

// ========================= Login =========================
int login(int client_sock, int acc_no, char *pass)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open accounts file\n", 31);
        return 0;
    }

    struct Account acc;
    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            // Check if account is active
            if (acc.active == 0)
            {
                write(client_sock, "ERR Account is deactivated. Please contact manager.\n", 53);
                fclose(fp);
                return 0;
            }

            if (strcmp(acc.password, pass) == 0)
            {
                if (acc.is_logged_in)
                {
                    write(client_sock, "ERR Account already logged in elsewhere\n", 40);
                    fclose(fp);
                    return 0;
                }
                acc.is_logged_in = 1;
                fseek(fp, -sizeof(acc), SEEK_CUR);
                fwrite(&acc, sizeof(acc), 1, fp);
                fflush(fp);
                write(client_sock, "OK Login Successful\n", 20);
                fclose(fp);
                return 1;
            }
            else
            {
                write(client_sock, "ERR Invalid credentials\n", 25);
                fclose(fp);
                return 0;
            }
        }
    }

    fclose(fp);
    write(client_sock, "ERR Account not found\n", 23);
    return 0;
}

void view_balance(int client_sock, int acc_no)
{
    FILE *fp = fopen("accounts.dat", "rb");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open file\n", 22);
        return;
    }

    struct Account acc;
    char msg[MAX];
    int found = 0;

    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            found = 1;
            snprintf(msg, sizeof(msg), "OK Balance: %.2f\n", acc.balance);
            break;
        }
    }
    fclose(fp);

    if (!found)
        strcpy(msg, "ERR Account not found\n");

    write(client_sock, msg, strlen(msg));
}

void deposit(int client_sock, int acc_no, float amount)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open file\n", 22);
        return;
    }

    struct Account acc;
    int found = 0;

    pthread_mutex_lock(&lock);
    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            found = 1;
            acc.balance += amount;
            fseek(fp, -sizeof(acc), SEEK_CUR);
            fwrite(&acc, sizeof(acc), 1, fp);
            break;
        }
    }
    fclose(fp);
    pthread_mutex_unlock(&lock);

    if (found)
    {
        // ✅ Log the transaction only when successful
        log_transaction(acc_no, "DEPOSIT", amount, -1);
        write(client_sock, "OK Deposit Successful\n", 22);
    }
    else
        write(client_sock, "ERR Account not found\n", 23);
}

void withdraw(int client_sock, int acc_no, float amount)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open file\n", 22);
        return;
    }

    struct Account acc;
    int found = 0;

    pthread_mutex_lock(&lock);
    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            found = 1;
            if (acc.balance >= amount)
            {
                acc.balance -= amount;
                fseek(fp, -sizeof(acc), SEEK_CUR);
                fwrite(&acc, sizeof(acc), 1, fp);

                // ✅ Log only successful withdrawal
                log_transaction(acc_no, "WITHDRAW", amount, -1);

                write(client_sock, "OK Withdraw Successful\n", 24);
            }
            else
            {
                write(client_sock, "ERR Insufficient Funds\n", 24);
            }
            break;
        }
    }
    fclose(fp);
    pthread_mutex_unlock(&lock);

    if (!found)
        write(client_sock, "ERR Account not found\n", 23);
}

void transfer(int client_sock, int from_acc, int to_acc, float amount)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open file\n", 22);
        return;
    }

    struct Account acc;
    struct Account from, to;
    int found_from = 0, found_to = 0;

    pthread_mutex_lock(&lock);
    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == from_acc)
        {
            from = acc;
            found_from = 1;
        }
        if (acc.acc_no == to_acc)
        {
            to = acc;
            found_to = 1;
        }
    }

    if (found_from && found_to && from.balance >= amount)
    {
        rewind(fp);
        while (fread(&acc, sizeof(acc), 1, fp))
        {
            if (acc.acc_no == from_acc)
            {
                acc.balance = from.balance - amount;
                fseek(fp, -sizeof(acc), SEEK_CUR);
                fwrite(&acc, sizeof(acc), 1, fp);
            }
            else if (acc.acc_no == to_acc)
            {
                acc.balance = to.balance + amount;
                fseek(fp, -sizeof(acc), SEEK_CUR);
                fwrite(&acc, sizeof(acc), 1, fp);
            }
        }
        // Log both sides of the transaction
        log_transaction(from_acc, "TRANSFER", amount, to_acc);
        log_transaction(to_acc, "RECEIVED", amount, from_acc);
        write(client_sock, "OK Transfer Successful\n", 24);
    }
    else
    {
        write(client_sock, "ERR Transfer Failed\n", 21);
    }

    fclose(fp);
    pthread_mutex_unlock(&lock);
}

void apply_loan(int client_sock, int acc_no, float amount)
{
    struct Loan loan;
    int last_id = 5000;

    // --- Step 1: Find last loan_id ---
    FILE *fp = fopen("loans.dat", "rb");
    if (fp)
    {
        while (fread(&loan, sizeof(struct Loan), 1, fp))
        {
            last_id = loan.loan_id; // keep updating until end
        }
        fclose(fp);
    }

    // --- Step 2: Create new loan entry ---
    loan.loan_id = last_id + 1;
    loan.acc_no = acc_no;
    loan.amount = amount;
    loan.assigned_emp_id = -1;
    strcpy(loan.status, "Pending");

    // --- Step 3: Append to loans.dat ---
    fp = fopen("loans.dat", "ab"); // append binary mode
    if (!fp)
    {
        write(client_sock, "ERR Cannot open loans.dat\n", 27);
        return;
    }

    fwrite(&loan, sizeof(struct Loan), 1, fp);
    fclose(fp);

    // --- Step 4: Send confirmation to client ---
    char msg[128];
    snprintf(msg, sizeof(msg),
             "OK Loan application submitted (Loan ID: %d, Amount: %.2f)\n",
             loan.loan_id, loan.amount);
    write(client_sock, msg, strlen(msg));
}

void change_password(int client_sock, int acc_no, char *newpass)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open file\n", 22);
        return;
    }

    struct Account acc;
    int found = 0;

    pthread_mutex_lock(&lock);

    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            strcpy(acc.password, newpass);
            fseek(fp, -sizeof(acc), SEEK_CUR);
            fwrite(&acc, sizeof(acc), 1, fp);
            found = 1;
            break;
        }
    }

    fclose(fp);
    pthread_mutex_unlock(&lock);

    if (found)
        write(client_sock, "OK Password Changed\n", 21);
    else
        write(client_sock, "ERR Account not found\n", 23);
}

void add_feedback(int client_sock, int acc_no, char *feedback)
{
    FILE *fp = fopen("feedback.dat", "a");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open feedback file\n", 31);
        return;
    }

    fprintf(fp, "Account %d: %s\n", acc_no, feedback);
    fclose(fp);

    write(client_sock, "OK Feedback Saved\n", 19);
}

void view_history(int client_sock, int acc_no)
{
    FILE *fp = fopen("transactions.dat", "rb");
    if (!fp)
    {
        write(client_sock, "ERR No transaction history found\n", 33);
        return;
    }

    struct Transaction t;
    char msg[MAX * 5] = ""; // allow multiple lines
    char line[256];
    int found = 0;

    // Read each transaction and match account number
    while (fread(&t, sizeof(t), 1, fp))
    {
        if (t.acc_no == acc_no)
        {
            found = 1;
            snprintf(line, sizeof(line),
                     "%s | Type: %-8s | Amount: %.2f | Target_account: %d\n",
                     t.date, t.type, t.amount, t.target_acc);
            strcat(msg, line);
        }
    }

    fclose(fp);

    if (!found)
        strcpy(msg, "No transactions found for this account.\n");

    write(client_sock, msg, strlen(msg));
}

void logout(int acc_no)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
        return;

    struct Account acc;
    while (fread(&acc, sizeof(acc), 1, fp))
    {
        if (acc.acc_no == acc_no)
        {
            acc.is_logged_in = 0; // ✅ reset flag
            fseek(fp, -sizeof(acc), SEEK_CUR);
            fwrite(&acc, sizeof(acc), 1, fp);
            fflush(fp);
            break;
        }
    }
    fclose(fp);
    printf("✅ Customer %d logged out successfully.\n", acc_no);
}

// employee

int employee_login(int client_sock, int emp_id, char *password)
{
    FILE *fp = fopen("employees.dat", "r+");
    if (!fp)
    {
        write(client_sock, "ERR Employee database missing\n", 31);
        return 0;
    }

    struct Employee emp;
    int found = 0;

    while (fread(&emp, sizeof(struct Employee), 1, fp) == 1)
    {
        if (emp.emp_id == emp_id)
        {
            found = 1;

            if (strcmp(emp.password, password) == 0)
            {
                if (emp.is_logged_in == 1)
                {
                    write(client_sock, "ERR Employee already logged in elsewhere\n", 41);
                    fclose(fp);
                    return 0;
                }

                emp.is_logged_in = 1;
                fseek(fp, -sizeof(struct Employee), SEEK_CUR);
                fwrite(&emp, sizeof(struct Employee), 1, fp);
                fflush(fp);
                fclose(fp);

                write(client_sock, "OK Employee login successful\n", 30);
                printf("👨‍💼 Employee %d logged in successfully.\n", emp_id);
                return 1;
            }
            else
            {
                write(client_sock, "ERR Invalid password\n", 22);
                fclose(fp);
                return 0;
            }
        }
    }

    fclose(fp);

    if (!found)
        write(client_sock, "ERR Employee not found\n", 24);

    return 0;
}

void employee_logout(int emp_id)
{
    FILE *fp = fopen("employees.dat", "r+");
    if (!fp)
        return;

    struct Employee emp;
    while (fread(&emp, sizeof(struct Employee), 1, fp) == 1)
    {
        if (emp.emp_id == emp_id)
        {
            emp.is_logged_in = 0; // mark as logged out
            fseek(fp, -sizeof(struct Employee), SEEK_CUR);
            fwrite(&emp, sizeof(struct Employee), 1, fp);
            fflush(fp);
            printf("👋 Employee %d logged out.\n", emp_id);
            break;
        }
    }

    fclose(fp);
}
int add_customer(int client_sock, int acc_no, const char *name, const char *password)
{
    if (acc_no <= 0)
    {
        write(client_sock, "ERR Invalid account number\n", 27);
        return 0;
    }

    if (!name || !password || strlen(name) == 0 || strlen(password) == 0)
    {
        write(client_sock, "ERR Name or password cannot be empty\n", 38);
        return 0;
    }

    pthread_mutex_lock(&lock);

    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        // Create file if it doesn't exist
        fp = fopen("accounts.dat", "w+b");
        if (!fp)
        {
            pthread_mutex_unlock(&lock);
            write(client_sock, "ERR Cannot open accounts file\n", 31);
            return 0;
        }
    }

    // Check for duplicate account number
    struct Account acc;
    while (fread(&acc, sizeof(acc), 1, fp) == 1)
    {
        if (acc.acc_no == acc_no)
        {
            fclose(fp);
            pthread_mutex_unlock(&lock);
            write(client_sock, "ERR Account number already exists\n", 34);
            return 0;
        }
    }

    // ✅ Create new account safely
    struct Account new_acc;
    memset(&new_acc, 0, sizeof(new_acc)); // <-- important fix

    new_acc.acc_no = acc_no;
    strncpy(new_acc.name, name, sizeof(new_acc.name) - 1);
    strncpy(new_acc.password, password, sizeof(new_acc.password) - 1);
    new_acc.balance = 0.0;
    new_acc.active = 1;
    new_acc.is_logged_in = 0; // must be initialized explicitly

    // ✅ Always append at end of file
    fseek(fp, 0, SEEK_END);
    fwrite(&new_acc, sizeof(new_acc), 1, fp);
    fflush(fp);
    fclose(fp);
    pthread_mutex_unlock(&lock);

    write(client_sock, "OK Customer added successfully\n", 31);
    printf("✅ Employee added new customer: %d (%s)\n", acc_no, name);
    return 1;
}

int modify_customer(int client_sock, int acc_no, const char *new_name, const char *new_pass)
{
    FILE *fp = fopen("accounts.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open accounts file\n", 31);
        return 0;
    }

    struct Account acc;
    int found = 0;

    printf("🔍 Searching for account %d to modify...\n", acc_no);

    while (fread(&acc, sizeof(acc), 1, fp) == 1)
    {
        if (acc.acc_no == acc_no)
        {
            found = 1;

            // Apply updates only if non-empty and not '-'
            if (new_name && strlen(new_name) > 0 && strcmp(new_name, "-") != 0)
            {
                strncpy(acc.name, new_name, sizeof(acc.name) - 1);
                acc.name[sizeof(acc.name) - 1] = '\0';
            }
            if (new_pass && strlen(new_pass) > 0 && strcmp(new_pass, "-") != 0)
            {
                strncpy(acc.password, new_pass, sizeof(acc.password) - 1);
                acc.password[sizeof(acc.password) - 1] = '\0';
            }

            // ✅ Remove any accidental newline characters
            trim_newline(acc.name);
            trim_newline(acc.password);

            fseek(fp, -sizeof(acc), SEEK_CUR);
            fwrite(&acc, sizeof(acc), 1, fp);
            fflush(fp);
            fclose(fp);

            printf("✏️ Modified customer %d (name=%s, pass=%s)\n", acc_no, acc.name, acc.password);
            write(client_sock, "OK Customer modified successfully\n", 34);
            return 1;
        }
    }

    fclose(fp);

    if (!found)
    {
        printf("❌ Account %d not found.\n", acc_no);
        write(client_sock, "ERR Customer account not found\n", 32);
    }

    return 0;
}
void view_assigned_loans(int client_sock, int emp_id)
{
    FILE *fp = fopen("loans.dat", "rb");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open loans.dat\n", 27);
        return;
    }

    struct Loan loan;
    char buffer[1024];
    char temp[128];
    int count = 0;

    strcpy(buffer, "📄 Assigned Loans:\n");
    strcat(buffer, "---------------------------------------------\n");
    strcat(buffer, "LoanID | AccNo | Amount  | EmpID | Status\n");
    strcat(buffer, "---------------------------------------------\n");

    while (fread(&loan, sizeof(struct Loan), 1, fp))
    {
        if (loan.assigned_emp_id == emp_id)
        {
            snprintf(temp, sizeof(temp), "%6d | %5d | %.2f | %6d | %s\n",
                     loan.loan_id, loan.acc_no, loan.amount,
                     loan.assigned_emp_id, loan.status);
            strcat(buffer, temp);
            count++;
        }
    }

    fclose(fp);

    if (count == 0)
    {
        write(client_sock, "No assigned loans found.\n", 26);
        return;
    }

    strcat(buffer, "---------------------------------------------\n");
    write(client_sock, buffer, strlen(buffer));
}

void update_loan_status(int client_sock, int loan_id, int emp_id, const char *action)
{
    FILE *fp = fopen("loans.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open loans.dat\n", 27);
        return;
    }

    struct Loan loan;
    int found = 0;

    while (fread(&loan, sizeof(struct Loan), 1, fp))
    {
        if (loan.loan_id == loan_id)
        {
            found = 1;

            // Validate employee assignment
            if (loan.assigned_emp_id != emp_id)
            {
                write(client_sock, "ERR You are not assigned to this loan\n", 38);
                fclose(fp);
                return;
            }

            // ---------------------- APPROVE ----------------------
            if (strcasecmp(action, "APPROVE") == 0)
            {
                strcpy(loan.status, "Approved");

                // ✅ Update loan status in loans.dat
                fseek(fp, -sizeof(struct Loan), SEEK_CUR);
                fwrite(&loan, sizeof(struct Loan), 1, fp);
                fflush(fp);
                fclose(fp);

                // ✅ Add loan amount to customer's balance
                FILE *fa = fopen("accounts.dat", "r+b");
                if (!fa)
                {
                    write(client_sock, "ERR Cannot open accounts.dat\n", 30);
                    return;
                }

                struct Account acc;
                int acc_found = 0;
                while (fread(&acc, sizeof(struct Account), 1, fa))
                {
                    if (acc.acc_no == loan.acc_no)
                    {
                        acc_found = 1;
                        acc.balance += loan.amount;
                        fseek(fa, -sizeof(struct Account), SEEK_CUR);
                        fwrite(&acc, sizeof(struct Account), 1, fa);
                        fflush(fa);
                        break;
                    }
                }
                fclose(fa);

                if (!acc_found)
                {
                    write(client_sock, "ERR Customer account not found\n", 32);
                    return;
                }

                // ✅ Record transaction in transactions.dat
                FILE *ft = fopen("transactions.dat", "ab");
                if (!ft)
                {
                    write(client_sock, "ERR Cannot open transactions.dat\n", 34);
                    return;
                }

                struct Transaction t;
                t.acc_no = loan.acc_no;
                strcpy(t.type, "Loan Credit");
                t.amount = loan.amount;
                t.target_acc = -1; // not used for loan

                // Get current date/time
                time_t now = time(NULL);
                struct tm *tm_info = localtime(&now);
                strftime(t.date, sizeof(t.date), "%Y-%m-%d %H:%M:%S", tm_info);

                fwrite(&t, sizeof(struct Transaction), 1, ft);
                fclose(ft);

                write(client_sock, "OK Loan approved, amount credited & recorded\n", 46);
                return;
            }

            // ---------------------- REJECT ----------------------
            else if (strcasecmp(action, "REJECT") == 0)
            {
                strcpy(loan.status, "Rejected");
                fseek(fp, -sizeof(struct Loan), SEEK_CUR);
                fwrite(&loan, sizeof(struct Loan), 1, fp);
                fflush(fp);
                fclose(fp);

                write(client_sock, "OK Loan rejected\n", 18);
                return;
            }

            // ---------------------- INVALID ----------------------
            else
            {
                write(client_sock, "ERR Invalid action\n", 20);
                fclose(fp);
                return;
            }
        }
    }

    fclose(fp);
    if (!found)
        write(client_sock, "ERR Loan ID not found\n", 23);
}

int update_employee_password(int client_sock, int emp_id, const char *new_pass)
{
    FILE *fp = fopen("employees.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open employees file\n", 32);
        return 0;
    }

    struct Employee emp;
    int found = 0;

    while (fread(&emp, sizeof(emp), 1, fp) == 1)
    {
        if (emp.emp_id == emp_id)
        {
            found = 1;
            strncpy(emp.password, new_pass, sizeof(emp.password) - 1);
            emp.password[sizeof(emp.password) - 1] = '\0';

            fseek(fp, -sizeof(emp), SEEK_CUR);
            fwrite(&emp, sizeof(emp), 1, fp);
            fflush(fp);
            fclose(fp);

            printf("🔑 Employee %d updated password to [%s]\n", emp_id, emp.password);
            return 1;
        }
    }

    fclose(fp);
    return 0;
}

// manager

int manager_login(int client_sock, int manager_id, char *pass)
{
    FILE *fp = fopen("managers.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open managers file\n", 31);
        return 0;
    }

    struct Manager mgr;
    int found = 0;

    while (fread(&mgr, sizeof(mgr), 1, fp))
    {
        if (mgr.manager_id == manager_id)
        {
            found = 1;

            // --- Password Check ---
            if (strcmp(mgr.password, pass) != 0)
            {
                write(client_sock, "ERR Invalid credentials\n", 25);
                fclose(fp);
                return 0;
            }

            // --- Already Logged In Check ---
            if (mgr.is_logged_in)
            {
                write(client_sock, "ERR Manager already logged in elsewhere\n", 40);
                fclose(fp);
                return -2;
            }

            // --- Check if any other manager is logged in ---
            rewind(fp);
            struct Manager temp;
            while (fread(&temp, sizeof(temp), 1, fp))
            {
                if (temp.is_logged_in && temp.manager_id != manager_id)
                {
                    write(client_sock, "ERR Another manager session active\n", 35);
                    fclose(fp);
                    return -3;
                }
            }

            // --- Mark Manager as Logged In ---
            fseek(fp, -(long)sizeof(mgr), SEEK_CUR);
            mgr.is_logged_in = 1;
            fwrite(&mgr, sizeof(mgr), 1, fp);
            fflush(fp);

            write(client_sock, "OK Manager login successful\n", 29);
            fclose(fp);
            return 1;
        }
    }

    fclose(fp);
    if (!found)
        write(client_sock, "ERR Manager ID not found\n", 26);

    return 0;
}

void view_all_loans(int client_sock)
{
    FILE *fp = fopen("loans.dat", "rb");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open loans.dat\n", 27);
        return;
    }

    struct Loan loan;
    char buffer[4096] = ""; // bigger buffer for safety
    char temp[256];
    int count = 0;

    strcat(buffer, "📄 Loan Applications:\n");
    strcat(buffer, "---------------------------------------------\n");
    strcat(buffer, "LoanID | AccNo | Amount  | EmpID | Status\n");
    strcat(buffer, "---------------------------------------------\n");

    while (fread(&loan, sizeof(struct Loan), 1, fp) == 1)
    {
        snprintf(temp, sizeof(temp),
                 "%6d | %5d | %.2f | %6d | %s\n",
                 loan.loan_id, loan.acc_no, loan.amount,
                 loan.assigned_emp_id, loan.status);
        strcat(buffer, temp);
        count++;
    }
    fclose(fp);

    if (count == 0)
    {
        write(client_sock, "No loan applications found.\n", 29);
        return;
    }

    strcat(buffer, "---------------------------------------------\n");

    // ✅ Send the full buffer to client
    write(client_sock, buffer, strlen(buffer));
}

void change_manager_password(int client_sock, int manager_id, const char *new_pass)
{
    FILE *fp = fopen("managers.dat", "rb+");
    if (!fp)
    {
        write(client_sock, "ERR Unable to open managers.dat\n", 32);
        return;
    }

    struct Manager m;
    int found = 0;

    // Read each record and find matching manager_id
    while (fread(&m, sizeof(struct Manager), 1, fp))
    {
        if (m.manager_id == manager_id)
        {
            found = 1;
            strcpy(m.password, new_pass); // update password

            // Move file pointer back to overwrite this record
            fseek(fp, -sizeof(struct Manager), SEEK_CUR);
            fwrite(&m, sizeof(struct Manager), 1, fp);

            write(client_sock, "Password updated successfully!\n", 32);
            break;
        }
    }

    if (!found)
    {
        write(client_sock, "ERR Manager ID not found\n", 26);
    }

    fclose(fp);
}

void assign_loan_to_employee(int client_sock, int loan_id, int emp_id)
{
    FILE *fp = fopen("loans.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open loans.dat\n", 27);
        return;
    }

    struct Loan loan;
    int found = 0;

    while (fread(&loan, sizeof(struct Loan), 1, fp))
    {
        if (loan.loan_id == loan_id)
        {
            found = 1;
            loan.assigned_emp_id = emp_id;
            strcpy(loan.status, "Assigned");

            fseek(fp, -sizeof(struct Loan), SEEK_CUR);
            fwrite(&loan, sizeof(struct Loan), 1, fp);
            fflush(fp);
            fclose(fp);

            char msg[100];
            snprintf(msg, sizeof(msg),
                     "OK Loan %d assigned to employee %d\n",
                     loan_id, emp_id);
            write(client_sock, msg, strlen(msg));
            return;
        }
    }

    fclose(fp);
    if (!found)
        write(client_sock, "ERR Loan ID not found\n", 23);
}
void view_customer_transactions(int client_sock, const char *acc_no_str)
{
    int acc_no = atoi(acc_no_str);
    FILE *fp = fopen("transactions.dat", "rb");
    if (!fp)
    {
        write(client_sock, "ERR No transaction history found\n__END__", 41);
        return;
    }

    struct Transaction t;
    char msg[4096] = "";
    char line[256];
    int found = 0;

    while (fread(&t, sizeof(t), 1, fp))
    {
        if (t.acc_no == acc_no)
        {
            found = 1;
            snprintf(line, sizeof(line),
                     "%s | Type: %-10s | Amount: %.2f | Target_acc: %d\n",
                     t.date, t.type, t.amount, t.target_acc);
            strcat(msg, line);
        }
    }

    fclose(fp);

    if (!found)
        strcpy(msg, "No transactions found for this account.\n");
    write(client_sock, msg, strlen(msg));
}

void view_all_feedback(int client_sock)
{
    FILE *fp = fopen("feedback.dat", "r");
    if (fp == NULL)
    {
        write(client_sock, "Error: Cannot open feedback file.\n", 35);
        return;
    }

    char line[256];
    char response[4096] = "";

    while (fgets(line, sizeof(line), fp))
    {
        strncat(response, line, sizeof(response) - strlen(response) - 1);
    }
    fclose(fp);

    if (strlen(response) == 0)
        strcpy(response, "No feedback available.\n");

    write(client_sock, response, strlen(response));
}

void manager_logout(int manager_id)
{
    FILE *fp = fopen("managers.dat", "r+b");
    if (!fp)
        return;

    struct Manager mgr;
    while (fread(&mgr, sizeof(mgr), 1, fp))
    {
        if (mgr.manager_id == manager_id)
        {
            mgr.is_logged_in = 0;
            fseek(fp, -sizeof(mgr), SEEK_CUR);
            fwrite(&mgr, sizeof(mgr), 1, fp);
            fflush(fp);
            break;
        }
    }

    fclose(fp);
}

int admin_login(int client_sock, int admin_id, const char *password)
{
    FILE *fp = fopen("admins.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open admins.dat\n", 28);
        return 0;
    }

    struct Admin
    {
        int admin_id;
        char username[50];
        char password[20];
        int is_logged_in;
    } admin;

    while (fread(&admin, sizeof(admin), 1, fp) == 1)
    {
        if (admin.admin_id == admin_id)
        {
            if (strcmp(admin.password, password) == 0)
            {
                if (admin.is_logged_in)
                {
                    fclose(fp);
                    return -2; // Already logged in
                }

                admin.is_logged_in = 1;
                fseek(fp, -sizeof(admin), SEEK_CUR);
                fwrite(&admin, sizeof(admin), 1, fp);
                fflush(fp);
                fclose(fp);
                printf("🟢 Administrator ID %d (%s) logged in.\n", admin.admin_id, admin.username);
                return 1; // success
            }
            else
            {
                fclose(fp);
                return -1; // wrong password
            }
        }
    }

    fclose(fp);
    return -1; // admin ID not found
}

void handle_add_employee(int client_sock, int emp_id, const char *name, const char *password)
{
    FILE *fp = fopen("employees.dat", "ab");
    if (!fp)
    {
        write(client_sock, "ERR Unable to open employees.dat\n", 33);
        return;
    }

    struct Employee e;
    e.emp_id = emp_id;
    strcpy(e.name, name);
    strcpy(e.password, password);
    e.is_logged_in = 0;

    fwrite(&e, sizeof(struct Employee), 1, fp);
    fclose(fp);

    write(client_sock, "✅ Employee added successfully!\n", 33);
}

int modify_employee(int client_sock, int emp_id, const char *new_name, const char *new_pass)
{
    FILE *fp = fopen("employees.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open employees.dat\n", 31);
        return 0;
    }

    struct Employee
    {
        int emp_id;
        char name[50];
        char password[20];
        int is_logged_in;
    } emp;

    int found = 0;

    printf("🔍 Searching for employee %d to modify...\n", emp_id);

    while (fread(&emp, sizeof(emp), 1, fp) == 1)
    {
        if (emp.emp_id == emp_id)
        {
            found = 1;

            // Apply updates only if non-empty and not '-'
            if (new_name && strlen(new_name) > 0 && strcmp(new_name, "-") != 0)
            {
                strncpy(emp.name, new_name, sizeof(emp.name) - 1);
                emp.name[sizeof(emp.name) - 1] = '\0';
            }
            if (new_pass && strlen(new_pass) > 0 && strcmp(new_pass, "-") != 0)
            {
                strncpy(emp.password, new_pass, sizeof(emp.password) - 1);
                emp.password[sizeof(emp.password) - 1] = '\0';
            }

            // ✅ Remove newline characters if any
            trim_newline(emp.name);
            trim_newline(emp.password);

            fseek(fp, -sizeof(emp), SEEK_CUR);
            fwrite(&emp, sizeof(emp), 1, fp);
            fflush(fp);
            fclose(fp);

            printf("✏️ Modified employee %d (name=%s, pass=%s)\n",
                   emp.emp_id, emp.name, emp.password);

            write(client_sock, "OK Employee modified successfully\n", 34);
            return 1;
        }
    }

    fclose(fp);

    if (!found)
    {
        printf("❌ Employee %d not found.\n", emp_id);
        write(client_sock, "ERR Employee not found\n", 24);
    }

    return 0;
}

int promote_employee(int emp_id)
{
    FILE *fe = fopen("employees.dat", "rb");
    FILE *fm = fopen("managers.dat", "ab"); // append new manager
    if (!fe || !fm)
    {
        if (fe) fclose(fe);
        if (fm) fclose(fm);
        return 0;
    }

    struct Employee e;
    struct Manager m;
    int found = 0;

    FILE *temp = fopen("temp.dat", "wb"); // temporary file to rebuild employees.dat

    while (fread(&e, sizeof(struct Employee), 1, fe))
    {
        if (e.emp_id == emp_id)
        {
            // ✅ Convert Employee → Manager
            m.manager_id = e.emp_id;
            strcpy(m.name, e.name);
            strcpy(m.password, e.password);
            m.is_logged_in = 0;

            fwrite(&m, sizeof(struct Manager), 1, fm);
            found = 1; // mark found
        }
        else
        {
            // keep other employees
            fwrite(&e, sizeof(struct Employee), 1, temp);
        }
    }

    fclose(fe);
    fclose(fm);
    fclose(temp);

    // ✅ Replace old employees.dat with updated file (employee removed)
    remove("employees.dat");
    rename("temp.dat", "employees.dat");

    return found;
}


int demote_manager(int mgr_id)
{
    FILE *fm = fopen("managers.dat", "rb");
    FILE *fe = fopen("employees.dat", "ab"); // append new employee
    if (!fm || !fe)
    {
        if (fm) fclose(fm);
        if (fe) fclose(fe);
        return 0;
    }

    struct Manager m;
    struct Employee e;
    int found = 0;

    FILE *temp = fopen("temp.dat", "wb"); // temporary file to rebuild managers.dat

    while (fread(&m, sizeof(struct Manager), 1, fm))
    {
        if (m.manager_id == mgr_id)
        {
            // ✅ Convert Manager → Employee
            e.emp_id = m.manager_id;
            strcpy(e.name, m.name);
            strcpy(e.password, m.password);
            e.is_logged_in = 0;

            fwrite(&e, sizeof(struct Employee), 1, fe);
            found = 1;
        }
        else
        {
            // keep other managers
            fwrite(&m, sizeof(struct Manager), 1, temp);
        }
    }

    fclose(fm);
    fclose(fe);
    fclose(temp);

    // ✅ Replace old managers.dat with updated file (manager removed)
    remove("managers.dat");
    rename("temp.dat", "managers.dat");

    return found;
}


int change_password_admin(int client_sock, int acc_no, const char *new_pass)
{
    FILE *fp = fopen("admins.dat", "r+b");
    if (!fp)
    {
        write(client_sock, "ERR Cannot open admins.dat\n", 28);
        return 0;
    }

    struct Account
    {
        int acc_no;
        char name[50];
        char password[20];
        float balance;
        int active;
        int is_logged_in;
    } acc;

    int found = 0;
    printf("🔍 Searching account %d for password update...\n", acc_no);

    while (fread(&acc, sizeof(acc), 1, fp) == 1)
    {
        if (acc.acc_no == acc_no)
        {
            found = 1;
            strncpy(acc.password, new_pass, sizeof(acc.password) - 1);
            acc.password[sizeof(acc.password) - 1] = '\0';

            fseek(fp, -sizeof(acc), SEEK_CUR);
            fwrite(&acc, sizeof(acc), 1, fp);
            fflush(fp);
            fclose(fp);

            printf("✅ Password updated for Admin Account %d\n", acc_no);
            return 1;
        }
    }

    fclose(fp);
    printf("❌ Account %d not found.\n", acc_no);
    return 0;
}

void administrator_logout(int admin_id)
{
    FILE *fp = fopen("admins.dat", "r+b");
    if (!fp)
    {
        perror("Error opening admins.dat");
        return;
    }

    struct Admin admin;

    while (fread(&admin, sizeof(admin), 1, fp))
    {
        if (admin.admin_id == admin_id)
        {
            admin.is_logged_in = 0;

            // Move file pointer one record back
            fseek(fp, -sizeof(admin), SEEK_CUR);

            // Write updated record
            fwrite(&admin, sizeof(admin), 1, fp);
            fflush(fp);

            printf("✅ Administrator (ID: %d) logged out successfully.\n", admin_id);
            break;
        }
    }

    fclose(fp);
}

// 🧹 Graceful shutdown handler
void handle_shutdown(int sig)
{
    (void)sig; // unused
    printf("\n🛑 Caught signal, shutting down server...\n");

    server_running = 0;

    if (server_fd > 0)
    {
        close(server_fd);
        printf("🔒 Closed server socket.\n");
    }

    pthread_mutex_destroy(&lock);
    printf("✅ Server shutdown complete.\n");
    exit(0);
}

// Forward declaration of handle_client
void *handle_client(void *arg);

int main()
{
    int new_sock;
    struct sockaddr_in address;
    socklen_t addrlen = sizeof(address);

    // 🔔 Register Ctrl+C and Ctrl+Z signals
    signal(SIGINT, handle_shutdown);  // Ctrl+C
    signal(SIGTSTP, handle_shutdown); // Ctrl+Z

    pthread_mutex_init(&lock, NULL);

    // ✅ Step 1: Create socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1)
    {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    // ✅ Step 2: Allow immediate reuse of port 5000
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
    {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

#ifdef SO_REUSEPORT
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) < 0)
    {
        perror("setsockopt(SO_REUSEPORT) failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }
#endif

    // ✅ Step 3: Configure address
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    // ✅ Step 4: Bind and check for errors
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0)
    {
        perror("Bind failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // ✅ Step 5: Listen
    if (listen(server_fd, 5) < 0)
    {
        perror("Listen failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("🚀 Bank Server running on port %d\n", PORT);

    // ✅ Step 6: Accept connections
    while (server_running)
    {
        addrlen = sizeof(address);
        new_sock = accept(server_fd, (struct sockaddr *)&address, &addrlen);

        if (!server_running)
            break; // if shutdown signal received, stop accepting

        if (new_sock < 0)
        {
            if (server_running)
                perror("Accept failed");
            continue;
        }

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, (void *)(intptr_t)new_sock) != 0)
        {
            perror("pthread_create failed");
            close(new_sock); // prevent leak
            continue;
        }
        pthread_detach(tid);
    }

    // ✅ Cleanup
    pthread_mutex_destroy(&lock);
    close(server_fd);
    printf("🧹 Server stopped cleanly.\n");

    return 0;
}