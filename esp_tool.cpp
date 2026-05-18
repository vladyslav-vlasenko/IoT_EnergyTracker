#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include <sstream>

using namespace std;

void clear() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void print_header() {
    cout << "================================\n";
    cout << "        ESP Device Tool\n";
    cout << "================================\n\n";
}

string get_input(const string& prompt) { // Get user input with a cleaner prompt
    string value;
    cout << prompt;
    getline(cin, value);
    return value;
}

string run_command(const string& cmd) { // Run a shell command and return the output to a string
    string result;
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) return "";
    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe))
        result += buffer;
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return result;
}

vector<string> parse_network_list(const string& json) { // Turn JSON into a more readable list
    vector<string> networks;
    string item;
    bool inside = false;

    for (char c : json) {
        if (c == '"') {
            if (inside) {
                networks.push_back(item);
                item.clear();
            }
            inside = !inside;
        } else if (inside) {
            item += c;
        }
    }
    return networks;
}

void scan_networks(const string& ip) {
    string cmd = "curl -s -X GET http://" + ip + "/hello";
    string response = run_command(cmd);

    vector<string> networks = parse_network_list(response);

    if (networks.empty()) {
        cout << "No networks found or could not reach device.\n";
        return;
    }

    cout << "\nAvailable networks:\n";
    for (int i = 0; i < networks.size(); i++) {
        cout << i + 1 << ". " << networks[i] << "\n";
    }
    cout << "\n";
}

void connect_network(const string& ip) {
    string ssid = get_input("Network name (SSID): ");
    string password = get_input("Password: ");

    string cmd = "curl -s -X POST"
                 " -H \"Password: " + password + "\""
                 " http://" + ip + "/connect_network?ssid=" + ssid;

    string response = run_command(cmd);
    cout << "\nResponse: " << response << "\n";
}

int main() {
    clear();
    print_header();

    string ip = get_input("ESP IP address: ");

    while (true) {
        cout << "\n--- Menu ---\n";
        cout << "\nCurrent IP: " << ip << "\n\n";
        cout << "1. Scan networks\n";
        cout << "2. Connect to network\n";
        cout << "3. Change IP\n";
        cout << "0. Exit\n\n";
        cout << "Choice: ";

        string choice;
        getline(cin, choice);

        if (choice == "1") {
            scan_networks(ip);
        } else if (choice == "2") {
            connect_network(ip);
        } else if (choice == "3") {
            ip = get_input("New IP address: ");
        } else if (choice == "0") {
            break;
        } else {
            cout << "Invalid choice.\n";
        }
    }

    return 0;
}