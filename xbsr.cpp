#include <windows.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <map>
#include <iostream>

using namespace std;

// --------------------------- Globals ---------------------------
string mode = "window";
vector<string> outputLines;

struct ButtonInfo {
    string id;
    string text;
    HWND hwnd;
};
vector<ButtonInfo> buttons;

// Button Event Map
map<string, int> buttonIds; // id -> index in buttons vector
map<string, string> buttonActions; // id -> script to run

// Variables
map<string,long long> vars;

// Loop / Label support
map<string,int> labels;

// Script lines
vector<string> lines;

// Loop stack for while
vector<int> loopStack;

// --------------------------- Helpers ---------------------------
string trim(string s)
{
    while(s.size() && (s[0]==' ' || s[0]=='\t')) s.erase(0,1);
    while(s.size() && (s.back()==' ' || s.back()=='\t')) s.pop_back();
    return s;
}

long long getValue(string v)
{
    if(vars.count(v)) return vars[v];
    // Try parse number
    try { return stoll(v); } catch(...) { return 0; }
}

string parseString(string s)
{
    s = trim(s);
    if(s.size()>=2 && s[0]=='"' && s.back()=='"') return s.substr(1,s.size()-2);
    if(vars.count(s)) return to_string(vars[s]);
    return s;
}

// --------------------------- Script Execution ---------------------------
void runScript(int startLine=0, int endLine=-1)
{
    if(endLine==-1) endLine = (int)lines.size();

    for(int i=startLine;i<endLine;i++)
    {
        string l = trim(lines[i]);
        if(l=="") continue;

        // ---------------- view.mode ----------------
        if(l.rfind("view.mode",0)==0)
        {
            if(l.find("console")!=string::npos) mode="console";
            else mode="window";
        }

        // ---------------- write ----------------
        else if(l.rfind("write ",0)==0)
        {
            string txt = parseString(l.substr(6));
            outputLines.push_back(txt);
            if(mode=="console") cout<<txt<<endl;
        }

        // ---------------- button ----------------
        else if(l.rfind("button ",0)==0)
        {
            stringstream ss(l.substr(7));
            string id,text;
            ss >> id;
            getline(ss,text);
            text = trim(text);
            text = parseString(text);

            ButtonInfo b; b.id=id; b.text=text; b.hwnd=NULL;
            buttons.push_back(b);
            buttonIds[id] = (int)buttons.size()-1;
        }

        // ---------------- if ----------------
        else if(l.rfind("if ",0)==0)
        {
            string a,op,b; stringstream ss(l.substr(3)); ss>>a>>op>>b;
            bool cond=false;
            long long va=getValue(a), vb=getValue(b);
            if(op=="==") cond=(va==vb);
            else if(op==">") cond=(va>vb);
            else if(op=="<") cond=(va<vb);

            if(!cond)
            {
                // skip to else or end
                while(i<endLine && lines[i]!="else" && trim(lines[i])!="end") i++;
            }
        }

        else if(l=="else")
        {
            // skip to end
            while(i<endLine && trim(lines[i])!="end") i++;
        }

        else if(l=="end")
        {
            // continue
        }

        // ---------------- while ----------------
        else if(l.rfind("while ",0)==0)
        {
            string a,op,b; stringstream ss(l.substr(6)); ss>>a>>op>>b;
            long long va=getValue(a), vb=getValue(b);
            bool cond=false;
            if(op==">") cond=(va>vb);
            if(op=="<") cond=(va<vb);
            if(op=="==") cond=(va==vb);

            if(cond)
            {
                loopStack.push_back(i);
            }
            else
            {
                // skip to end
                while(i<endLine && trim(lines[i])!="end") i++;
            }
        }

        // ---------------- goto / label ----------------
        else if(l.rfind("label ",0)==0)
        {
            string name=l.substr(6);
            labels[name]=i;
        }

        else if(l.rfind("goto ",0)==0)
        {
            string name=l.substr(5);
            if(labels.count(name)) i=labels[name];
        }

        // ---------------- variable assignment ----------------
        else if(l.find("=")!=string::npos)
        {
            stringstream ss(l); string name,eq,val; ss>>name>>eq>>val;
            vars[name]=getValue(val);
        }

        // ---------------- button click event ----------------
        else if(l.rfind("on ",0)==0)
        {
            // Syntax: on btn1.click goto labelname
            stringstream ss(l.substr(3));
            string btn,event,action,label;
            ss >> btn >> event >> label;
            if(event=="click") buttonActions[btn]=label;
        }
    }
}

// --------------------------- Window ---------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch(msg)
    {
        case WM_COMMAND:
        {
            int id = LOWORD(wParam);
            for(auto &b:buttons)
            {
                if((int)b.hwnd == id)
                {
                    if(buttonActions.count(b.id))
                    {
                        string lbl = buttonActions[b.id];
                        if(labels.count(lbl)) runScript(labels[lbl], (int)lines.size());
                    }
                    else
                        MessageBoxA(hwnd, b.text.c_str(), "Button clicked", MB_OK);
                }
            }
            break;
        }
        case WM_DESTROY: PostQuitMessage(0); break;
        default: return DefWindowProc(hwnd,msg,wParam,lParam);
    }
    return 0;
}

// --------------------------- Main ---------------------------
int main(int argc,char* argv[])
{
    if(argc<2)
    {
        MessageBoxA(NULL,"Usage: xbsr script.xbs","XBS",MB_OK);
        return 0;
    }

    ifstream file(argv[1]);
    string line;
    while(getline(file,line)) lines.push_back(line);

    // Labels first pass
    for(int i=0;i<(int)lines.size();i++)
    {
        string l=trim(lines[i]);
        if(l.rfind("label ",0)==0) labels[l.substr(6)]=i;
    }

    // Run script
    runScript();

    if(mode=="console") return 0;

    // ---------------- Window mode ----------------
    HINSTANCE hInstance = GetModuleHandle(NULL);
    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "XBSWindow";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0,"XBSWindow","XBS Window",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,CW_USEDEFAULT,600,400,
        NULL,NULL,hInstance,NULL);

    ShowWindow(hwnd, SW_SHOW);

    // Buttons
    int y=50;
    for(int i=0;i<(int)buttons.size();i++)
    {
        buttons[i].hwnd = CreateWindowA("BUTTON", buttons[i].text.c_str(),
            WS_TABSTOP|WS_VISIBLE|WS_CHILD|BS_DEFPUSHBUTTON,
            50, y, 120, 30, hwnd, (HMENU)(i+1), hInstance, NULL);
        y+=50;
    }

    // Message loop
    MSG msg={};
    while(GetMessage(&msg,NULL,0,0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}