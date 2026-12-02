#ifdef _WIN32
#include <windows.h>
#endif
#include <iostream>
#include <ostream>
#include <istream>
#include <unordered_map>
#include <fstream>
#include <stdexcept>
#include <cctype>
#include <cstdio>
#include <string>

#include <SDL2/SDL.h>

#include "planet_generator.h"
#include "orbital_math.h"
#include "orbit_generator.h"
#include "SGP4.h"
#include "nlohmann/json.hpp"

#include <curl/curl.h>
#include <GL/glu.h>
#define  TLE_CHECKSUM_IDX               69
#define  SAT_ID_LENGTH                  5

#define  TLE_PLACEHOLDER          "000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"

using namespace nlohmann;

#define DEBUG      1
#define RELEASE    0

#define MODE        DEBUG        

bool is_running  = true;
std::FILE* erroroutput = fopen("D:/ProgrammingProjects/Satellite_Tracker/error.txt", "w");

void minsky(int * x, int *y)
{
    *x -= *y >> 4;
    *y += *x >> 4;
}

//c:\users\gpepi\appdata\local\programs\python\python39\python.exe -m pip install --upgrade pip
struct TLE_Element
{
    double epoch_year;
    double epoch_day;
    double inclination;
    double raan; //Right Ascension of Ascending Node
    double perigree;
    double anomaly;
    double eccentricity;
    double mean_motion;
    double b_drag;
    std::string tle;
    //std::string sub = str.substr(start_index, length)
    //TLE is separated into two lines
    //WE NEED
    /*
        Epoch year      -       19–20 - (line 1)
        Epoch day               21–32 - (line 1)
        Inclination             9–16
        RAAN    18–25
        Argument of perigree    35–42
        Mean anomaly    44–51
        Eccentricity    27–33
        Mean motion     53–63
        B* drag         54–61
    
    */
};

/*
    Epoch year and day- used for propogation time
    Inclination, RAAN, perigree, and anomaly - used for orbital orientation
    Mean motion - sets orbit size and period

    B_drag and eccentricity - 

*/
   
/*

Our procedure -
1: Make call to N2Yo
2: populate Entry with our recieved JSON object
3: populate TLE_Element of Entry with nav data
4: Update with new nav data information

*/

//delegate connectivity to a separate manager, not the dictionary

class RequestManager
{
    public: 
    RequestManager();
    static size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata);
    json get_sat_request(){return (this->curl_return);}
    void getDataFromURL(std::string sid);
    bool checksum();
    protected:
    
    private:
    std::string api_key = "6M9QZG-6FVM3G-L9BFLH-5TYH";
    json curl_return;
    std::string str_curl_return; 
};

RequestManager::RequestManager()
{
    printf("RequestManager Instantiated\n");
}

size_t RequestManager::write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) 
{
    size_t total_size = size * nmemb;
    static_cast<std::string*>(userdata)->append(ptr, total_size);
    
    return total_size;
}


void RequestManager::getDataFromURL(std::string sid)
{
    try{
        CURL* curl = curl_easy_init();
        std::string body = "";
    
        long status_code = 0;
    // return "https://api.n2yo.com/rest/v1/satellite/tle/%s&apiKey=%s" % (satellite_id, api_key);
        std::string s_url = "https://api.n2yo.com/rest/v1/satellite/tle/" + sid + "&apiKey=" + api_key;

        curl_easy_setopt(curl, CURLOPT_URL, s_url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &RequestManager::write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

        CURLcode res = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status_code);
        curl_easy_cleanup(curl);

        if(res != CURLE_OK || status_code != 200)
        {
            curl_easy_strerror(res);
        } 
        
        std::cout << "beginning curl return " << std::endl;
        //this->curl_return = json::parse(body); 
        this->str_curl_return = body;
        std::cout << body << std::endl;
        std::cout << str_curl_return << std::endl;

        if(curl_return.contains("error")) printf("Error: %s\n",curl_return.at("error"));
        try{
            this->curl_return = json::parse(body);
            std::cout << "json parse" << std::endl;
        }catch(const nlohmann::json::parse_error& e)
        {
            std::cerr << "JSON parse error: " << e.what() << "\n";
            std::cerr << "Raw response was: [" << body << "]\n";
        }
        
    }catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
    }
        //returns a parsed JSON object - we then extract the values from n2yo's json value
}

bool RequestManager::checksum()
{
    std::string z = curl_return.at("tle"); //we don't need to store a whole string, get rid of this when it works
    std::string x = z.substr(0,69);
    std::string y = z.substr(72, 141);

    int total = 0;
       
    for(int i = 0; i < TLE_CHECKSUM_IDX; i++)
    {
        if(std::isdigit(x[i])) total += x[i] - '0';
        else if(std::isalpha(x[i]) || (x[i] == '+') || (x[i] == '.')) total += 0;
        else if(x[i] == '-') total += 1; 
    }
    if((total % 10) == (x[TLE_CHECKSUM_IDX]))
    {
        total = 0;
        for(auto j: y)
        {
            if(std::isdigit(j)) total += j - '0';
            else if(std::isalpha(j) || (j == '+') || (j == '.')) total += 0;
            else if(j == '-') total += 1;       
        }   
        if((total % 10) == (y[TLE_CHECKSUM_IDX])) return true;
        else return false;
    }else return false;

    return false;
}

RequestManager * request_manager = new RequestManager();
extern RequestManager * request_manager;

struct Entry
{
    public:
    Entry(json j, int i);
    double parse_tle_exp(std::string s);

    TLE_Element tle;
    int entry_id;
    int satellite_id;
    std::string satellite_name;
    int transactions_count;

    std::string launch_number;
    std::string launch_year;
    std::string launch_piece;
    std::string epoch_day;
    std::string epoch_year;
    std::string ballistic_coefficient;
    std::string radiation_drag;
    std::string latitude;
    std::string longitude;
    std::string azimuth;
    std::string elevation;
    std::string ra;
    std::string declination;
    std::string timestamp;
};

Entry::Entry(json j, int i)
{
    try
    {

    if(j.contains("info"))
    {
        satellite_name = j.at("info").at("satname").get<std::string>();
        satellite_id   = j.at("info").at("satid").get<int>();
        entry_id       = i;
        if(!j.at("info").at("tle").empty())
        {
            std::string t = j.at("tle").get<std::string>();
            size_t nl = t.find('\n');
            std::string x = t.substr(0, nl);
            std::string y = t.substr(nl + 1);

            int yy = std::stoi(x.substr(18, 2));
            tle.epoch_year = (yy < 57) ? 2000 + yy : 1900 + yy;
            tle.epoch_day  = std::stod(x.substr(20, 12));
            tle.b_drag     = parse_tle_exp(x.substr(53, 8));

            tle.inclination  = std::stod(y.substr(8, 8));
            tle.raan         = std::stod(y.substr(17, 8));
            tle.perigree     = std::stod(y.substr(34, 8));
            tle.anomaly      = std::stod(y.substr(43, 8));
            tle.eccentricity = std::stod("0." + y.substr(26, 7));
            tle.mean_motion  = std::stod(y.substr(52, 11));
        }
    }

    }
    catch(...)
    {
        std::cerr << "JSON error occurred" << std::endl;
    }

}

double Entry::parse_tle_exp(std::string s)
{
    s.erase(0, s.find_first_not_of(' '));
    double mantissa = std::stod(s.substr(0, s.size() - 2)) * 1e-5;
    int    exponent = std::stoi(s.substr(s.size() - 2));
    return mantissa * std::pow(10.0, exponent);
}
/*
void from_json(const json& j, Entry& p)
{
    
    if(j.contains("error"))
    {
        std::cout << j.dump() << std::endl;
        //NOTE remember, eventually i want a FULL UI, this should also call some routine to update our UI
    }else
    {
        const auto &x = j.at("info");
        x.at("satid").get_to(p.satellite_id);
        x.at("satname").get_to(p.satellite_name);
        x.at("transactionscount").get_to(p.transactions_count);
        x.at("tle").get_to(p.t_string);
    }
}
*/


std::unordered_map<int, Entry>satellite_dictionary = {};

class SatelliteDictionary
{
    public:
    SatelliteDictionary(int ins);
    void readEntry(int entry);                                    //reads an entry from the dictionary
    Entry accessEntry(int entry);                         //accesses an object from the dictionary
    bool createEntry(std::string id);                    //creates a new entry entirely
    void populate_entry(Entry * entry);
    void propogate_tle(TLE_Element tle);    //makes the calls to orbital_math
    void displayJSON(json j);
    void viewAllEntries();
    void viewEntry(int entry);
    protected:
    int instance;

    std::vector<Entry> user_satcat;
    TLE_Element * current_element = nullptr;            //calls to Orbital Math occur one tle call at a time, we don't need an array of TLE's but one which is constantly updated.

    std::unordered_map<int, Entry>satellite_dictionary = {};
    std::vector<Entry*> fast_satellite_dictionary;          //fast_satellite_dictionary is pointers to unordered_map entries;


    json satcat;
    private:
    void generateSatCat();

};

SatelliteDictionary::SatelliteDictionary(int ins)
{
    std::cout << "Satellite Dictionary constructor called" << std::endl;
    this->instance = ins;
    std::cout << "constructor called" << std::endl;
    generateSatCat();
}

void SatelliteDictionary::populate_entry(Entry * entry)
{
    std::string s = entry->tle.tle;
    if(s.empty())
    {
        std::cout << "Object " << entry->satellite_name << " - ID - " << entry->satellite_id << " has no current TLE data." << std::endl;
        return;
    }

    entry->launch_year = s.substr(9,2);
    entry->launch_number = s.substr(11,3);
    entry->launch_piece = s.substr(14,3);

    entry->epoch_year = s.substr(19,1);
    entry->epoch_day  = s.substr(21,11);

    entry->ballistic_coefficient = s.substr(33,10);
    entry->radiation_drag        = s.substr(53,8);
    /*
          self.ballistic_coefficient = launchData[33:43]
        self.radiation_drag = launchData[53:61]
    */
}

void SatelliteDictionary::viewAllEntries()
{
    std::cout << "null" << std::endl;
}

void SatelliteDictionary::viewEntry(int entry)
{
    Entry e = satellite_dictionary.at(entry);
    std::cout << " NAME: " << e.satellite_name << " ID: " << e.satellite_id << "LAUNCH YEAR: " << e.launch_year << std::endl;
    std::cout << " LATITUDE: " << e.latitude << "LONGITUDE: " << e.longitude << std::endl; 
}

void SatelliteDictionary::propogate_tle(TLE_Element tle)
{
    //entry point for actual math
    /*
    double radius = radius_of_curvature(tle.)
    */
   std::cout << "null" << std::endl;
}

bool SatelliteDictionary::createEntry(std::string id)
{
    if(request_manager == NULL)
    {
        printf("Error: Request Manager uninstantiated:\n");
        return false;
    }

    request_manager->getDataFromURL(id);
    int cur_id = satellite_dictionary.size() + 1;

    std::cout << "get data from url called" << std::endl;
    
    Entry new_entry(request_manager->get_sat_request(), cur_id);
    std::cout << "new entry called" << std::endl;
    
try{
    auto [iterator, success] = satellite_dictionary.emplace(cur_id, new_entry);
    if(!success)
    {
        printf("Failure to add Entry %s at position %d\n",id.c_str(), cur_id);
        return false;
    }else
    {
        populate_entry(&new_entry);
        printf("New Entry %s added at position %d\n",id.c_str(), cur_id);
        readEntry(cur_id);
        return true;
    }
}catch(const std::runtime_error& e)
{
    std::cerr << e.what() << std::endl;
    printf("New Entry %s failed for unknown reason.\n",id.c_str());
    return false;    
}
    return false;
}

void SatelliteDictionary::readEntry(int entry)
{
    //we can use binary search as the SATIDs are sorted
    int pivot = 0;
    int left = 0;
    int right = user_satcat.size() - 1;
    while(left <= right)
    {
        pivot = left + (right - left) / 2;
        if(user_satcat[pivot].satellite_id == entry)
        {
            std::cout << "Your text here" << std::endl;
        }
        else if(user_satcat[pivot].satellite_id > entry) right = pivot - 1;
        else left = pivot + 1;
    } 
    std::cout << "ERROR" << std::endl;
    return;  
}

Entry SatelliteDictionary::accessEntry(int entry)
{
    //we can use binary search as the SATIDs are sorted
    int pivot = 0;
    int left = 0;
    int right = user_satcat.size() - 1;
    while(left <= right)
    {
        pivot = left + (right - left) / 2;
        if(user_satcat[pivot].satellite_id == entry) return user_satcat[entry];
        else if(user_satcat[pivot].satellite_id > entry) right = pivot - 1;
        else left = pivot + 1;
    } 
    return user_satcat[left];
}

void displayJSON(json j)
{
    for(auto& x: j)
    {
        j.dump();
        std::cout << std::endl;
    }
}

void SatelliteDictionary::generateSatCat()
{
    std::ifstream f("satcat.json");
    
}
SatelliteDictionary * d_tron = new SatelliteDictionary(1);

class SatTracker
{
    public:
    SatTracker();
    void selectSatellite();
    void displayLaunchData();
    void displayEpochData();
    void displayOrbitalData();

    //"https://api.n2yo.com/rest/v1/satellite/tle/%s&apiKey=%s" % (tracked_satellite.satellite_id, tracked_satellite.satellite_api_key)
    protected:
    char * getLaunchData();      //returns a data object instead of displaying data     
    char * getEpochData();
    char * getOrbitalData();
    
    const double gec = 1.082626 * std::pow(10, -3); //geopotential coefficient
    const double eqr = 6378.137;                    //Earth's equatorial radius
    private:
    const char * api_key = "6M9QZG-6FVM3G-L9BFLH-5TYH";

};

SatTracker::SatTracker()
{
    std::cout << "SatTracker constructor called" << std::endl;
}

void SatTracker::selectSatellite()
{
    std::cout << "selectSatellite() called" << std::endl;
}

SatTracker * s_tron              = new SatTracker();

//float radius, unsigned int rings, unsigned int sectors

#define CMD_ENTER_ID            1
#define CMD_VIEW_ENTRY          2
#define CMD_VIEW_DICT           3
#define CMD_VIEW_EARTH          4
#define CMD_CLOSE_PROGRAM       5

void display()
{
    if (glViewport == nullptr) std::fprintf(stderr, "glViewport not loaded!\n");
    try{
        int const win_width = WINDOW_WIDTH;
        int const win_height = WINDOW_HEIGHT;
        float const win_aspect = (float)win_width / (float)win_height;

        glViewport(0, 0, win_width, win_height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluPerspective(45, win_aspect, 1, 10);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

    #if DRAW_WIREFRAME
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    #endif
    }
    catch(const std::exception& e)
    {
        std::fputs(e.what(), erroroutput);
        std::fflush(erroroutput);
        std::fprintf(stderr, "%s\n", e.what());
    }
}

void displayCommands()
{
    std::cout << "* - - - - - - - - - - - - - - - - - - - - *" << std::endl;
    std::cout << "* ENTER SATELLITE ID                  1   *" << std::endl;
    std::cout << "* VIEW ENTRY FROM CATALOG             2   *" << std::endl;
    std::cout << "* VIEW SATELLITE DICTIONARY           3   *" << std::endl;
    std::cout << "* VIEW EARTH                          4   *" << std::endl;
    std::cout << "* CLOSE PROGRAM                       5   *" << std::endl;
    std::cout << "* - - - - - - - - - - - - - - - - - - - - *" << std::endl;
}

void displayTestSequence()
{
 SDL_Event e;
    while (SDL_PollEvent(&e)) 
    {
                    SDL_Window* window = SDL_CreateWindow(
                    "Placeholder", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                    WINDOW_HEIGHT, WINDOW_WIDTH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);  
                        
                    SDL_GLContext ctx = SDL_GL_CreateContext(window);
                    if (!ctx) { /* handle error */ return ; }
    
                    if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
                    std::fprintf(stderr, "Failed to load OpenGL functions\n");
                        return;
                    }
                    std::printf("GL version: %s\n", glGetString(GL_VERSION));
                    try{
                    glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
                    glColor3f(1.0f, 0.0f, 0.0f);   // solid red

                    printf("Beginning sphere generation:\n");
                    PlanetGenerator * earth          = new PlanetGenerator(1, 12, 24); // tweak to find the best looking sphere
                    earth->outputAsText();
                    display();

                    earth->draw(0, 0, -5);
                    SDL_GL_SwapWindow(window);
                }
                catch(const std::exception& e)
            {
                std::fputs(e.what(), erroroutput);
                std::fflush(erroroutput);
                std::fprintf(stderr, "%s\n", e.what());
            }
            catch(...)
            {
            std::fputs(SDL_GetError(), erroroutput);
            std::fflush(erroroutput);
            std::fprintf(stderr, "SDL Other Error: %s\n", SDL_GetError());
            }

        SDL_GL_SetSwapInterval(1);
        glEnable(GL_DEPTH_TEST);
        
    if(e.key.keysym.sym == SDLK_ESCAPE)
    {
        std::fclose(erroroutput);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
} 
}

int main(int argc, char* argv[] )
{
    if(!erroroutput)
    {
        std:perror("Failed to open file:\n");
        return 1;
    }else{
        std::fputs("File write sucessful", erroroutput);
        std::fflush(erroroutput);
    }
    if(SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::fputs("SDL_Init failed", erroroutput);
        std::fflush(erroroutput);
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;        
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    bool running        = true;
    bool window_running = false;
    std::string input = "";
    int cmd;
    int entry;

    while(running)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e)) 
        {
            if (e.type == SDL_QUIT) running = false;
        }

            restart_loop:
            displayCommands();
            std::cout << "Awaiting Command..." << std::endl;
            std::cin >> cmd;
            switch (cmd)
            {
                case CMD_ENTER_ID:    
                    std::cout << "Enter NORAD satellite ID: " << std::endl;
                    std::cin >> entry;
                    std::cout << "Entered " << entry << std::endl;

                    input = std::to_string(entry);
                    for(auto x: input)
                    {
                        if(!std::isdigit(x))
                        {
                            std::cout << "Invalid ID" << std::endl;
                            input = "";
                            break;
                        }
                    }
                    if(input.size() < SAT_ID_LENGTH)
                    {
                        while(input.size() < SAT_ID_LENGTH) input.insert(0, 1, '0');
                    }
                    d_tron->createEntry(input);      
                    break;
                case CMD_VIEW_ENTRY:  
                    std::cout << "Enter NORAD satellite ID: " << std::endl;
                    std::cin >> input;
                    d_tron->readEntry(entry);      
                    break;                
                case CMD_VIEW_DICT:     
                    d_tron->viewAllEntries();
                    break;
                case CMD_VIEW_EARTH:    
                    window_running = true;
                    while(window_running)
                    {
                            SDL_Window* window = SDL_CreateWindow(
                            "Placeholder", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                            WINDOW_HEIGHT, WINDOW_WIDTH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);  
                        
                            SDL_GLContext ctx = SDL_GL_CreateContext(window);
                            if (!ctx) { /* handle error */ return 1; }

                    
                            if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
                            std::fprintf(stderr, "Failed to load OpenGL functions\n");
                            return 1;
                        }
                        std::printf("GL version: %s\n", glGetString(GL_VERSION));
                        try{
                            glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
                            glColor3f(1.0f, 0.0f, 0.0f);   // solid red

                            if (!window) { /* handle error */ return 1; }
                            printf("Beginning sphere generation:\n");
                            PlanetGenerator * earth          = new PlanetGenerator(1, 12, 24); // tweak to find the best looking sphere
                            earth->outputAsText();
                            display();

                            earth->draw(0, 0, -5);
                            SDL_GL_SwapWindow(window);
                        }
                        catch(const std::exception& e)
                        {
                            std::fputs(e.what(), erroroutput);
                            std::fflush(erroroutput);
                            std::fprintf(stderr, "%s\n", e.what());
                        }
                        catch(...)
                        {
                            std::fputs(SDL_GetError(), erroroutput);
                            std::fflush(erroroutput);
                            std::fprintf(stderr, "SDL Other Error: %s\n", SDL_GetError());
                        }

                        while (SDL_PollEvent(&e))
                        {
                            if (e.key.keysym.sym == SDLK_ESCAPE) 
                            {
                                window_running = false;
                                std::fclose(erroroutput);
                                SDL_GL_DeleteContext(ctx);
                                SDL_DestroyWindow(window);
                                SDL_Quit();
                            }

                            SDL_GL_SetSwapInterval(1);
                            glEnable(GL_DEPTH_TEST);
                        }                        
                    }

                    goto restart_loop;
                    break;
                case CMD_CLOSE_PROGRAM:
                    std::cout << "Closing program" << std::endl;     
                    running = false;
                    break;
                default:
                    std::cout << "Invalid Command " << cmd << " Entered" << std::endl;
                    goto restart_loop;
                    break;
            }                 // closes switch
    } 
return 0;                    
}

#if 0
int main(int argc, char* argv[])
{
    if (!erroroutput) {
        std::perror("Failed to open file");
        return 1;
    }else{
        std::fputs("File write successful", erroroutput);
        std::fflush(erroroutput);
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) 
    {
        std::fputs("SDL_Init failed", erroroutput);
        std::fflush(erroroutput);
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    bool running        = true;
    bool window_running = false;
    std::string input = "";
    int cmd;
    int entry;
#if (MODE == DEBUG)
    SDL_Event e;
    while (SDL_PollEvent(&e)) 
    {
                    SDL_Window* window = SDL_CreateWindow(
                    "Placeholder", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                    WINDOW_HEIGHT, WINDOW_WIDTH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);  
                        
                    SDL_GLContext ctx = SDL_GL_CreateContext(window);
                    if (!ctx) { /* handle error */ return 1; }
    
                    if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
                    std::fprintf(stderr, "Failed to load OpenGL functions\n");
                    return 1;
                    }
                    std::printf("GL version: %s\n", glGetString(GL_VERSION));
                    try{
                    glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
                    glColor3f(1.0f, 0.0f, 0.0f);   // solid red

                    if (!window) { /* handle error */ return 1; }
                    printf("Beginning sphere generation:\n");
                    PlanetGenerator * earth          = new PlanetGenerator(1, 12, 24); // tweak to find the best looking sphere
                    earth->outputAsText();
                    display();

                    earth->draw(0, 0, -5);
                    SDL_GL_SwapWindow(window);
                }
                catch(const std::exception& e)
            {
                std::fputs(e.what(), erroroutput);
                std::fflush(erroroutput);
                std::fprintf(stderr, "%s\n", e.what());
            }
            catch(...)
            {
            std::fputs(SDL_GetError(), erroroutput);
            std::fflush(erroroutput);
            std::fprintf(stderr, "SDL Other Error: %s\n", SDL_GetError());
            }

        SDL_GL_SetSwapInterval(1);
        glEnable(GL_DEPTH_TEST);
        
    if(e.key.keysym.sym == SDLK_ESCAPE)
    {
        std::fclose(erroroutput);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
}
#elif (MODE == RELEASE)
    while(running)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e)) 
        {
            if (e.type == SDL_QUIT) running = false;
        }

            restart_loop:
            displayCommands();
            std::cout << "Awaiting Command..." << std::endl;
            std::cin >> cmd;
            switch (cmd)
            {
                case CMD_ENTER_ID:    
                    std::cout << "Enter NORAD satellite ID: " << std::endl;
                    std::cin >> entry;
                    for(auto x: input)
                    {
                        if(!std::isdigit(x))
                        {
                            std::cout << "Invalid ID" << std::endl;
                            input = "";
                            break;
                        }
                    }
                    if(input.size() < SAT_ID_LENGTH)
                    {
                        while(input.size() < SAT_ID_LENGTH) input.insert(0, 1, '0');
                    }
                    std::cout << "getdatafromurl(input)\n" << std::endl;
                    d_tron->createEntry(input);      
                    break;
                case CMD_VIEW_DICT:     
                    d_tron->viewAllEntries();
                    break;
                case CMD_VIEW_ENTRY:  
                    std::cout << "Enter NORAD satellite ID: " << std::endl;
                    std::cin >> input;
                    d_tron->readEntry(entry);      
                    break;
                case CMD_CLOSE_PROGRAM:
                    std::cout << "Closing program" << std::endl;     
                    running = false;
                    break;
                case CMD_VIEW_EARTH:    
                    window_running = true;
                    while(window_running)
                    {
                            SDL_Window* window = SDL_CreateWindow(
                            "Placeholder", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                            WINDOW_HEIGHT, WINDOW_WIDTH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);  
                        
                            SDL_GLContext ctx = SDL_GL_CreateContext(window);
                            if (!ctx) { /* handle error */ return 1; }

                    
                            if (!gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
                            std::fprintf(stderr, "Failed to load OpenGL functions\n");
                            return 1;
                        }
                         std::printf("GL version: %s\n", glGetString(GL_VERSION));
                        while (SDL_PollEvent(&e))
                        {
                            if (e.key.keysym.sym == SDLK_ESCAPE) 
                            {
                                window_running = false;
                                std::fclose(erroroutput);
                                SDL_GL_DeleteContext(ctx);
                                SDL_DestroyWindow(window);
                                SDL_Quit();
                            }
                            try{
                                glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
                                glColor3f(1.0f, 0.0f, 0.0f);   // solid red

                                if (!window) { /* handle error */ return 1; }
                                printf("Beginning sphere generation:\n");
                                PlanetGenerator * earth          = new PlanetGenerator(1, 12, 24); // tweak to find the best looking sphere
                                earth->outputAsText();
                                display();

                                earth->draw(0, 0, -5);
                                SDL_GL_SwapWindow(window);
                            }
                            catch(const std::exception& e)
                            {
                                std::fputs(e.what(), erroroutput);
                                std::fflush(erroroutput);
                                std::fprintf(stderr, "%s\n", e.what());
                            }
                            catch(...)
                            {
                                std::fputs(SDL_GetError(), erroroutput);
                                std::fflush(erroroutput);
                                std::fprintf(stderr, "SDL Other Error: %s\n", SDL_GetError());
                            }

                            SDL_GL_SetSwapInterval(1);
                            glEnable(GL_DEPTH_TEST);
                        }                        
                    }

                    goto restart_loop;
                    break;
                default:
                    std::cout << "Invalid Command " << cmd << " Entered" << std::endl;
                    goto restart_loop;
                    break;
            }                 // closes switch
    }                         // closes while(running)
#endif
    return 0;
}                        
#endif
