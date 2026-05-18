#ifdef __GNUC__
  #include <bits/stdc++.h>
#else
  #include <iostream>
  #include <string>
  #include <sstream>
  #include <array>
  #include <cstdio>
  #include <memory>
  #include <optional>
  #include <regex>
#endif

using namespace std;

#ifdef _WIN32
  #define POPEN  _popen
  #define PCLOSE _pclose
#else
  #define POPEN  popen
  #define PCLOSE pclose
#endif

static string run_cmd(const string& cmd) {
    array<char, 256> buf{}; // buffer to hold command output
    string result;
    unique_ptr<FILE, decltype(&PCLOSE)> pipe(POPEN(cmd.c_str(), "r"), PCLOSE); // open a pipe to run the command
    if (!pipe) return {};
    while (fgets(buf.data(), buf.size(), pipe.get()))
        result += buf.data();
    return result;
}

static void rtrim(string& s) {
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back())))
        s.pop_back();
}

optional<string> current_ssid() {

#if defined(_WIN32)
    string out = run_cmd("netsh wlan show interfaces");
    istringstream iss(out);
    string line;
    // match "SSID : something" but NOT "BSSID : ..."
    regex re(R"(^\s*SSID\s*:\s*(.+?)\s*$)");
    while (getline(iss, line)) {
        // if (line.find("BSSID") != string::npos) continue; // not needed due to regex
        smatch m;
        if (regex_match(line, m, re)) return m[1].str();
    }
    return nullopt;
#endif

}

int main() {
  auto ssid = current_ssid();
  if (ssid){
        cout << "Connected to: " << *ssid << '\n';
  }
  else {
        cout << "Not connected to Wi-Fi\n";
  }
    return 0;
}