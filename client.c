#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <signal.h>

#define PORT 5000
#define MAX 1024

int sock;
int logged_in = 0;
int current_acc = -1;

int show_customer_menu();
void handle_customer_choice(int choice);
int show_employee_menu();
void handle_employee_choice(int choice);
int show_manager_menu();
int handle_admin_menu();

void handle_exit(int sig)
{
    printf("\n🔒 Client shutting down (signal %d)...\n", sig);
    if (sock > 0)
        close(sock);
    exit(0);
}

// 🔁 Helper to connect/reconnect to the server
int connect_to_server()
{
    int new_sock;
    struct sockaddr_in server_addr;

    new_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (new_sock < 0)
    {
        perror("Socket creation failed");
        return -1;
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    if (connect(new_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
    {
        perror("Connection failed");
        close(new_sock);
        return -1;
    }

    printf("✅ Connected successfully to Bank Server.\n");
    return new_sock;
}

void clear_input_buffer()
{
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
        ;
}

void trim_newline(char *str)
{
    size_t len = strlen(str);
    if (len > 0 && str[len - 1] == '\n')
        str[len - 1] = '\0';
}

int main()
{
    signal(SIGINT, handle_exit);
    signal(SIGTSTP, handle_exit);

    char buffer[MAX], acc[10], pass[20], choice[5];

    sock = connect_to_server();
    if (sock < 0)
        exit(1);

    while (1)
    {
        printf("\nConnected to Bank Server\n");
        printf("Choose Role:\n1. Customer\n2. Employee\n3. Manager\n4. Administrator\n5. Exit\nEnter choice: ");
        scanf("%s", choice);

        // 🧍 CUSTOMER LOGIN
        if (strcmp(choice, "1") == 0)
        {
            printf("Enter Account No: ");
            scanf("%s", acc);
            printf("Enter Password: ");
            scanf("%s", pass);

            char login_cmd[MAX];
            snprintf(login_cmd, sizeof(login_cmd), "LOGINC %s %s", acc, pass);
            send(sock, login_cmd, strlen(login_cmd), 0);

            int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (n <= 0)
            {
                printf("⚠️ Server disconnected.\n");
                break;
            }

            buffer[n] = '\0';
            printf("Server: %s\n", buffer);

            if (strncmp(buffer, "OK", 2) == 0)
            {
                logged_in = 1;
                current_acc = atoi(acc);
                int result = show_customer_menu();

                if (result == 1) // customer logged out
                {
                    printf("\n✅ Customer logged out successfully.\n");
                    logged_in = 0;
                    current_acc = -1;

                    continue;
                }
                else if (result == 2)
                {
                    printf("👋 Exiting program...\n");
                    break;
                }
            }
            else
            {
                printf("❌ Login failed. Please try again.\n");
            }
        }

        // 👨‍💼 EMPLOYEE LOGIN
        else if (strcmp(choice, "2") == 0)
        {
            printf("Enter Employee ID: ");
            scanf("%s", acc);
            printf("Enter Password: ");
            scanf("%s", pass);

            char login_cmd[MAX];
            snprintf(login_cmd, sizeof(login_cmd), "LOGINE %s %s", acc, pass);
            send(sock, login_cmd, strlen(login_cmd), 0);

            int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (n <= 0)
            {
                printf("⚠️ Server disconnected.\n");
                break;
            }

            buffer[n] = '\0';
            printf("Server: %s\n", buffer);

            if (strncmp(buffer, "OK", 2) == 0)
            {
                logged_in = 1;
                current_acc = atoi(acc);
                int result = show_employee_menu();

                if (result == 1) // employee logged out
                {
                    printf("\n✅ Employee logged out successfully.\n");
                    logged_in = 0;
                    current_acc = -1;
                    continue;
                }
                else if (result == 2)
                {
                    printf("👋 Exiting program...\n");
                    break;
                }
            }
            else
            {
                printf("❌ Employee login failed. Please try again.\n");
            }
        }
        // 🧑‍💼 MANAGER LOGIN
        else if (strcmp(choice, "3") == 0)
        {
            char manager_id[10], pass[20];
            printf("Enter Manager ID: ");
            scanf("%s", manager_id);
            printf("Enter Password: ");
            scanf("%s", pass);

            char login_cmd[MAX];
            snprintf(login_cmd, sizeof(login_cmd), "LOGMAN %s %s", manager_id, pass);
            send(sock, login_cmd, strlen(login_cmd), 0);

            int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (n <= 0)
            {
                printf("⚠️ Server disconnected.\n");
                break;
            }

            buffer[n] = '\0';
            printf("Server: %s\n", buffer);

            if (strncmp(buffer, "OK", 2) == 0)
            {
                logged_in = 1;
                current_acc = atoi(manager_id);

                int result = show_manager_menu();

                if (result == 1)
                {
                    printf("\n✅ Manager logged out successfully.\n");
                    logged_in = 0;
                    current_acc = -1;
                    continue;
                }
                else if (result == 2)
                {
                    printf("👋 Exiting program...\n");
                    break;
                }
            }
            else
            {
                printf("❌ Invalid Manager credentials.\n");
            }
        }
        // 🧑‍💼 ADMINISTRATOR LOGIN
        else if (strcmp(choice, "4") == 0)
        {
            char admin_id[10], pass[20];
            printf("Enter Admin ID: ");
            scanf("%s", admin_id);
            printf("Enter Password: ");
            scanf("%s", pass);

            char login_cmd[MAX];
            snprintf(login_cmd, sizeof(login_cmd), "LOGIN_ADMIN %s %s", admin_id, pass);
            send(sock, login_cmd, strlen(login_cmd), 0);

            int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
            if (n <= 0)
            {
                printf("⚠️ Server disconnected.\n");
                break;
            }

            buffer[n] = '\0';
            printf("Server: %s\n", buffer);

            if (strncmp(buffer, "OK", 2) == 0)
            {
                logged_in = 1;
                int result = handle_admin_menu();

                if (result == 1)
                {
                    printf("\n✅ Admin logged out successfully.\n");
                    logged_in = 0;
                    continue;
                }
                else if (result == 2)
                {
                    printf("👋 Exiting program...\n");
                    break;
                }
            }
            else
            {
                printf("❌ Login failed. Please try again.\n");
            }
        }

        // 🚪 EXIT
        else if (strcmp(choice, "5") == 0)
        {
            printf("👋 Goodbye!\n");
            break;
        }
        else
        {
            printf("❌ Invalid choice. Try again.\n");
        }
    }

    if (sock > 0)
        close(sock);
    return 0;
}

/*=============================
    CUSTOMER FUNCTIONS
=============================*/

int show_customer_menu()
{
    int choice;
    while (1)
    {
        printf("\n--- Customer Menu ---\n");
        printf("1. View Balance\n");
        printf("2. Deposit\n");
        printf("3. Withdraw\n");
        printf("4. Transfer\n");
        printf("5. Apply for a Loan\n");
        printf("6. Change Password\n");
        printf("7. Add Feedback\n");
        printf("8. View Transaction History\n");
        printf("9. Logout\n");
        printf("10. Exit\n");
        printf("Enter choice: ");
        scanf("%d", &choice);
        getchar(); // Clear newline

        handle_customer_choice(choice);

        if (choice == 9)
            return 1; // logout
        else if (choice == 10)
            return 2; // exit
    }
}

void handle_customer_choice(int choice)
{
    char req[MAX], buffer[MAX];
    int to_acc;
    float amt;

    memset(req, 0, sizeof(req));
    memset(buffer, 0, sizeof(buffer));

    switch (choice)
    {
    case 1:
        snprintf(req, sizeof(req), "BALANCE %d", current_acc);
        break;

    case 2:
        printf("Enter amount to deposit: ");
        scanf("%f", &amt);
        snprintf(req, sizeof(req), "DEPOSIT %d %.2f", current_acc, amt);
        break;

    case 3:
        printf("Enter amount to withdraw: ");
        scanf("%f", &amt);
        snprintf(req, sizeof(req), "WITHDRAW %d %.2f", current_acc, amt);
        break;

    case 4:
        printf("Enter target account: ");
        scanf("%d", &to_acc);
        printf("Enter amount: ");
        scanf("%f", &amt);
        snprintf(req, sizeof(req), "TRANSFER %d %d %.2f", current_acc, to_acc, amt);
        break;

    case 5:
        printf("Enter loan amount: ");
        scanf("%f", &amt);
        snprintf(req, sizeof(req), "LOAN %d %.2f", current_acc, amt);
        break;

    case 6:
    {
        char new_pass[20];
        printf("Enter new password: ");
        scanf("%s", new_pass);
        snprintf(req, sizeof(req), "CHPASS %d %s", current_acc, new_pass);
        break;
    }

    case 7:
    {
        char feedback[200];
        printf("Enter your feedback: ");
        getchar();
        fgets(feedback, sizeof(feedback), stdin);
        feedback[strcspn(feedback, "\n")] = 0;
        snprintf(req, sizeof(req), "FEEDBACK %d %s", current_acc, feedback);
        break;
    }

    case 8:
        snprintf(req, sizeof(req), "HISTORY %d", current_acc);
        break;

    case 9:
        snprintf(req, sizeof(req), "LOGOUT %d", current_acc);
        send(sock, req, strlen(req), 0);
        printf("Logging out...\n");
        recv(sock, buffer, sizeof(buffer) - 1, 0);
        printf("Server: %s\n", buffer);
        return;

    case 10:
        printf("👋 Exiting client...\n");
        exit(0);

    default:
        printf("⚠️ Invalid choice.\n");
        return;
    }

    // Send request
    send(sock, req, strlen(req), 0);

    int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (n > 0)
    {
        buffer[n] = '\0';
        printf("Server: %s\n", buffer);
    }
    else
    {
        printf("⚠️ No response from server.\n");
    }
}

/*


// employee functionalities



*/
int show_employee_menu()
{
    int choice;
    while (1)
    {
        printf("\n--- Employee Menu ---\n");
        printf("1. Add New Customer\n");
        printf("2. Modify Customer Details\n");
        printf("3. View Assigned Loan Applications\n");
        printf("4. Approve/Reject Loans\n");
        printf("5. View Customer Transactions\n");
        printf("6. Change Password\n");
        printf("7. Logout\n");
        printf("8. Exit\n");
        printf("Enter choice: ");
        scanf("%d", &choice);
        handle_employee_choice(choice);

        if (choice == 7)
            return 1; // logout
        else if (choice == 8)
            return 2; // exit
    }
}

void handle_employee_choice(int choice)
{
    char req[MAX], buffer[MAX];
    char user_acc[10], name[50], pass[20];
    float amt;

    switch (choice)
    {
    case 1: // Add New Customer
        printf("Enter New Customer Account No: ");
        scanf("%s", user_acc);
        printf("Enter Name: ");
        scanf("%s", name);
        printf("Enter Password: ");
        scanf("%s", pass);
        snprintf(req, sizeof(req), "ADD_CUST %s %s %s", user_acc, name, pass);
        break;

    case 2: // ✅ Modify Customer
    {
        int acc_no;
        char new_name[50];
        char new_pass[20];

        printf("Enter Account No to Modify: ");
        scanf("%d", &acc_no);
        clear_input_buffer(); // ✅ Flush leftover newline

        printf("Enter New Name (or - to skip): ");
        fgets(new_name, sizeof(new_name), stdin);
        trim_newline(new_name); // ✅ remove trailing newline

        printf("Enter New Password (or - to skip): ");
        fgets(new_pass, sizeof(new_pass), stdin);
        trim_newline(new_pass); // ✅ remove trailing newline

        snprintf(req, sizeof(req), "MOD_CUST %d %s %s\n", acc_no, new_name, new_pass);
        break;
    }
    case 3:
        snprintf(req, sizeof(req), "VIEW_LOANS_EMP\n");
        break;
    case 4: // ✅ Approve / Reject Loan
    {
        int loan_id;
        char decision[20];

        printf("Enter Loan ID: ");
        scanf("%d", &loan_id);

        printf("Enter decision (APPROVE / REJECT): ");
        scanf("%s", decision);

        snprintf(req, sizeof(req), "UPDATE_LOAN %d %s\n", loan_id, decision);
        break;
    }

        //  New case: View Customer Transactions
    case 5:
    {
        char acc_no[10];
        printf("Enter Customer Account No: ");
        scanf("%s", acc_no);
        snprintf(req, sizeof(req), "VIEW_TXNS %s", acc_no);
        break;
    }

    case 6: // Employee change own password
    {
        char pass[20];
        printf("Enter New Password: ");
        scanf("%s", pass);

        snprintf(req, sizeof(req), "EMPCHPASS %d %s", current_acc, pass);
        break;
    }
    case 7:
        printf("Logging out...\n");

        snprintf(req, sizeof(req), "LOGOUT_EMP %d", current_acc);
        break;
    case 9:
        printf("Exiting...\n");
        exit(0);
    default:
        printf("Invalid choice.\n");
        return;
    }

    send(sock, req, strlen(req), 0);
    int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (n > 0)
    {
        buffer[n] = '\0';
        printf("Server: %s\n", buffer);
    }
    else
    {
        printf("No response from server.\n");
    }
}

int show_manager_menu()
{
    int choice;
    char req[MAX], buffer[MAX];
    int acc_no, emp_id, loan_id;
    char feedback[200], pass[20];

    while (1)
    {
        printf("\n========== 👨‍💼 MANAGER MENU ==========\n");
        printf("1. Activate Customer Account\n");
        printf("2. Deactivate Customer Account\n");
        printf("3. View All Loan Details\n");
        printf("4. Assign Loan Process to Employee\n");
        printf("5. Review Customer Feedback\n");
        printf("6. Change Password\n");
        printf("7. Logout\n");
        printf("8. Exit\n");
        printf("Enter your choice: ");
        scanf("%d", &choice);

        memset(req, 0, sizeof(req));
        memset(buffer, 0, sizeof(buffer));

        switch (choice)
        {
        case 1:
            printf("Enter Customer Account No to Activate: ");
            scanf("%d", &acc_no);
            snprintf(req, sizeof(req), "ACTIVATE %d", acc_no);
            break;

        case 2:
            printf("Enter Customer Account No to Deactivate: ");
            scanf("%d", &acc_no);
            snprintf(req, sizeof(req), "DEACTIVATE %d", acc_no);
            break;

        case 3:
            snprintf(req, sizeof(req), "VIEW_LOANS");
            break;

        case 4:
            printf("Enter Loan ID to assign: ");
            scanf("%d", &loan_id);
            printf("Enter Employee ID to assign to: ");
            scanf("%d", &emp_id);
            snprintf(req, sizeof(req), "ASSIGN_LOAN %d %d", loan_id, emp_id);
            break;

        case 5:
            snprintf(req, sizeof(req), "VIEW_FEEDBACK");
            break;

        case 6:
            printf("Enter New Password: ");
            scanf("%s", pass);
            snprintf(req, sizeof(req), "MANCHPASS %d %s", current_acc, pass);
            break;

        case 7:
            snprintf(req, sizeof(req), "LOGOUT_MAN %d", current_acc);
            send(sock, req, strlen(req), 0);
            recv(sock, buffer, sizeof(buffer) - 1, 0);
            buffer[strcspn(buffer, "\n")] = 0;
            printf("Server: %s\n", buffer);
            return 1; // logout

        case 8:
            printf("👋 Exiting...\n");
            return 2; // exit program

        default:
            printf("❌ Invalid choice.\n");
            continue;
        }

        // Send request
        send(sock, req, strlen(req), 0);

        int n = recv(sock, buffer, sizeof(buffer) - 1, 0);
        if (n > 0)
        {
            buffer[n] = '\0';
            printf("Server: %s\n", buffer);
        }
        else
        {
            printf("⚠️ No response from server.\n");
        }
    }

    return 0;
}

// Administrator

int handle_admin_menu()
{
    int choice;
    
    while (1)
    {
        char req[256], buffer[4096];
        printf("\n========== 🛠️ ADMIN MENU ==========\n");
        printf("1. Add New Bank Employee\n");
        printf("2. Modify Customer Details\n");
        printf("3. Modify Employee Details\n");
        printf("4. Manage User Roles\n");
        printf("5. Change Password\n");
        printf("6. Logout\n");
        printf("7. Exit\n");
        printf("Enter choice: ");
        scanf("%d", &choice);

        switch (choice)
        {
        case 1:
        {
            int emp_id;
            char name[50], pass[20];

            printf("Enter Employee ID: ");
            scanf("%d", &emp_id);
            printf("Enter Employee Name: ");
            scanf("%s", name);
            printf("Enter Employee Password: ");
            scanf("%s", pass);

            // 🧾 Send formatted request to server
            snprintf(req, sizeof(req), "ADD_EMP %d %s %s", emp_id, name, pass);
            send(sock, req, strlen(req), 0);
            break;
        }

        case 2:
            int acc_no;
            char new_name[50];
            char new_pass[20];

            printf("Enter Account No to Modify: ");
            scanf("%d", &acc_no);
            clear_input_buffer(); // ✅ Flush leftover newline

            printf("Enter New Name (or - to skip): ");
            fgets(new_name, sizeof(new_name), stdin);
            trim_newline(new_name); // ✅ remove trailing newline

            printf("Enter New Password (or - to skip): ");
            fgets(new_pass, sizeof(new_pass), stdin);
            trim_newline(new_pass); // ✅ remove trailing newline

            snprintf(req, sizeof(req), "MOD_CUST %d %s %s\n", acc_no, new_name, new_pass);
            send(sock, req, strlen(req), 0);
            break;

        case 3:
            int acc_no1;
            char new_name1[50];
            char new_pass1[20];
            printf("Enter Account No to Modify: ");
            scanf("%d", &acc_no1);
            clear_input_buffer(); // ✅ Flush leftover newline

            printf("Enter New Name (or - to skip): ");
            fgets(new_name1, sizeof(new_name1), stdin);
            trim_newline(new_name1); // ✅ remove trailing newline

            printf("Enter New Password (or - to skip): ");
            fgets(new_pass1, sizeof(new_pass1), stdin);
            trim_newline(new_pass1); // ✅ remove trailing newline

            snprintf(req, sizeof(req), "MOD_EMP %d %s %s\n", acc_no1, new_name1, new_pass1);
            send(sock, req, strlen(req), 0);
            break;

        case 4:
            char action[10];
            int id;
            char req[MAX], buffer[MAX];

            printf("\n========== 🧭 MANAGE ROLES ==========\n");
            printf("1. Promote Employee to Manager\n");
            printf("2. Demote Manager to Employee\n");
            printf("Enter choice (1 or 2): ");
            scanf("%s", action);

            if (strcmp(action, "1") == 0)
                strcpy(action, "promote");
            else if (strcmp(action, "2") == 0)
                strcpy(action, "demote");
            else
            {
                printf("❌ Invalid choice.\n");
                break;
            }

            printf("Enter ID to %s: ", action);
            scanf("%d", &id);

            // ✅ Build and send the request
            snprintf(req, sizeof(req), "MAKE_ROLES %s %d", action, id);
            send(sock, req, strlen(req), 0);
            break;

        case 5:
        {
            char pass[20];
            printf("Enter New Password: ");
            scanf("%s", pass);

            snprintf(req, sizeof(req), "CHANGE_PASS %d %s", current_acc, pass);
            send(sock, req, strlen(req), 0);
            break;
        }

        case 6:

            snprintf(req, sizeof(req), "LOGOUT_ADMIN %d", current_acc);
            send(sock, req, strlen(req), 0);
            recv(sock, buffer, sizeof(buffer) - 1, 0);
            buffer[strcspn(buffer, "\n")] = 0;
            printf("Server: %s\n", buffer);
            return 1; // logout

        case 7:
            printf("Exiting...\n");
            return 2;

        default:
            printf("Invalid choice.\n");
            break;
        }
        int n = read(sock, buffer, sizeof(buffer) - 1);
        buffer[n] = '\0';
        printf("%s\n", buffer);
    }
}
