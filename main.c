#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <time.h>
#include <math.h>
#include <windows.h>
#include <process.h>
#include <limits.h>
#include <direct.h>
#include "GL/gl.h"
#include "GL/glu.h"
#include "GL/glut.h"
#include "GL/glext.h"
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define M_PI 3.14159265358979323846
#define NUM_RAYS 1920
#define DEFAULT_LENGTH 2000.0
#define SCREEN_WIDTH 1920
#define SCREEN_HEIGHT 1080
#define MOVE_SPEED 10.0
#define TURN_SPEED 0.5
#define CENTER_X SCREEN_WIDTH / 2
#define CENTER_Y SCREEN_HEIGHT / 2
#define MAP_WIDTH 51
#define MAP_HEIGHT 51
#define NUM_BUFFERS 2
#define ENEMY_COLLISION_RADIUS 25.0
#define NUM_NOISE_TEXTURES 20
#define NOISE_FRAME_DELAY 2
#define MAX_STATIC_DISTANCE 5000.0
#define FLASHLIGHT_ANGLE 45.0
#define FLASHLIGHT_RANGE 5000.0
#define FLASHLIGHT_INTENSITY 4.0
#define FLASHLIGHT_SOFTNESS 0.2
#define MENU 0
#define IN_GAME 1
#define STORY 2
#define FADE_IN 0
#define DISPLAY 1
#define FADE_OUT 2
#define PAUSE 3
#define NUM_PORTAL_FRAMES 6
#define NUM_PORTALS MAP_WIDTH * MAP_HEIGHT / 10

int MAP[MAP_WIDTH][MAP_HEIGHT];
int gameState = MENU;
int FOV = 75;
int MOVE_KEYS[4] = {0, 0, 0, 0};
int hoverStart = 0;
int hoverQuit = 0;
int currentNoiseTexture = 0;
int frameCounter = 0;

double PLAYER_POS_X = CENTER_X;
double PLAYER_POS_Y = CENTER_Y;
double PLAYER_DIR = 90.0;

float walkBobbingOffset = 0.0f;
float walkBobbingSpeed = 0.1f;
float walkBobbingAmount = 10.0f;
float verticalOffset = 0.0f;

volatile int isWalking = 0;
volatile int isAmbientActive = 1;
volatile int isSoundPlaying = 0;
volatile int flashlightOn = 1;

HANDLE soundMutex;

GLuint textureID;
GLuint noiseTextures[NUM_NOISE_TEXTURES];
GLuint noiseTextureID;
GLuint flashlightMaskTexture;
GLuint enemyTextureID;
GLuint titleTexture;
GLuint portalTextures[NUM_PORTAL_FRAMES];
int isFadingIn = 0;
float fadeAlpha = 1.0f;
GLuint fadeStartTime = 0;


typedef struct { double x; double y; int textureIndex; int frameCounter; } Portal;
Portal portals[NUM_PORTALS];

typedef struct { double x; double y; } Enemy;
Enemy enemy;

typedef struct { int x, y; } Node;
typedef struct { Node parent; bool visited; } PathNode;
PathNode pathGrid[MAP_WIDTH][MAP_HEIGHT];

typedef struct { double startX; double startY; double length; double radDir; double hitX; double hitY; int side; double wallX; } ray;
ray rays[NUM_RAYS];

typedef struct { float x, y, width, height; const char* text; } Button;
Button startButton;
Button quitButton;

char command[512];

int currentStoryScreen = 0;
int storyFadeState = FADE_IN;
float storyFadeAlpha = 0.0f;
GLuint storyStartTime = 0;
const char* storyTexts[][3] = {
    {"It is raining so bad...", "The road is flooded. No way forward.", NULL},
    {"What's this?", "A staircase in the middle of nowhere?", NULL},
    {"Better than nothing...", "I'll wait there until the rain ends.", NULL},
    {"Strange... The air feels colder here.", "*A faint draft brushes past me.*", NULL},
    {"This is deeper than expected...", "How long have I been walking down?", NULL},
    {"*Trips and falls down*", "What the hell!? The stairs vanished?", NULL},
    {"It's pitch black...", "I can't see anything.", NULL},
    {"Wait... My flashlight!", "*Clicks* ... Phew, still works.", NULL},
    {"The walls are damp brick.", "There is a strange red substance on them.", NULL},
    {"Hello?!", "Is anyone there?", NULL},
    {"*Silence...*", "Then... *a strange noise.*", NULL},
    {"*A slow, distorted sound...*", "Like something shifting.", NULL},
    {"My heart pounds.", "I can't stay here.", NULL},
    {"No stairs. No exits.", "I have to find another way out.", NULL}
};
int numStoryScreens = 14;


int menuFadeOut = 0;
GLuint menuFadeOutStartTime = 0;
float menuFadeOutAlpha = 0.0f;


double degToRad(double deg){
    return deg * M_PI / 180.0;
}

#define NUM_MENU_PARTICLES 300
#define MENU_PARTICLE_SPEED 0.3
#define PULSE_SPEED 0.02f

typedef struct {
    float x, y;
    float dx, dy;
    float life;
    float maxLife;
} MenuParticle;

MenuParticle menuParticles[NUM_MENU_PARTICLES];
GLuint menuBackgroundTexture;
GLuint titleTextTexture;
GLuint eyeTexture;
float menuPulse = 0.0f;

void setCursor(const char *cursorFile) {
    HCURSOR hCursor = LoadCursorFromFile(cursorFile);
    if (hCursor != NULL) {
        SetCursor(hCursor);
    } else {
        printf("Failed to load cursor file: %s\n", cursorFile);
    }
}

void drawText(float x, float y, const char* text) {
    glRasterPos2f(x, y);
    for (const char* c = text; *c != '\0'; c++) {
        glutBitmapCharacter(GLUT_BITMAP_TIMES_ROMAN_24, *c);
    }
}

void loadMenuTextures() {
    int width, height, channels;
    unsigned char *data = stbi_load("textures/menu.png", &width, &height, &channels, 0);
    if (data) {
        glGenTextures(1, &menuBackgroundTexture);
        glBindTexture(GL_TEXTURE_2D, menuBackgroundTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16.0f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        if (channels == 4) {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        } else {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, width, height, GL_RGB, GL_UNSIGNED_BYTE, data);
        }

        stbi_image_free(data);
    } else {
        printf("Failed to load texture: %s\n", stbi_failure_reason());
    }

    data = stbi_load("textures/logo.png", &width, &height, &channels, 0);
    if (data) {
        glGenTextures(1, &titleTextTexture);
        glBindTexture(GL_TEXTURE_2D, titleTextTexture);
        
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        if (channels == 4) {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        } else {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, width, height, GL_RGB, GL_UNSIGNED_BYTE, data);
        }

        stbi_image_free(data);
    } else {
        printf("Failed to load texture: %s\n", stbi_failure_reason());
    }
}

void initMenuParticles() {
    for(int i = 0; i < NUM_MENU_PARTICLES; i++) {
        menuParticles[i].x = rand() % SCREEN_WIDTH;
        menuParticles[i].y = rand() % SCREEN_HEIGHT;
        menuParticles[i].dx = (rand()%1000/500.0f - 1.0f) * MENU_PARTICLE_SPEED;
        menuParticles[i].dy = (rand()%1000/500.0f - 1.0f) * MENU_PARTICLE_SPEED;
        menuParticles[i].life = rand() % 100 + 50;
        menuParticles[i].maxLife = menuParticles[i].life;
    }
}

void updateMenuParticles() {
    for(int i = 0; i < NUM_MENU_PARTICLES; i++) {
        menuParticles[i].x += menuParticles[i].dx;
        menuParticles[i].y += menuParticles[i].dy;
        
        if(menuParticles[i].x < 0 || menuParticles[i].x > SCREEN_WIDTH || 
           menuParticles[i].y < 0 || menuParticles[i].y > SCREEN_HEIGHT) {
            menuParticles[i].x = rand() % SCREEN_WIDTH;
            menuParticles[i].y = rand() % SCREEN_HEIGHT;
        }
        
        menuParticles[i].life--;
        if(menuParticles[i].life <= 0) {
            menuParticles[i].x = rand() % SCREEN_WIDTH;
            menuParticles[i].y = rand() % SCREEN_HEIGHT;
            menuParticles[i].life = rand() % 100 + 50;
            menuParticles[i].maxLife = menuParticles[i].life;
        }
    }
}


#define MAX_RAINDROPS 2000
#define RAIN_INTENSITY 0.7// 0-1
#define LIGHTNING_CHANCE 0.0005
#define RAIN_SPAWN_MARGIN 2000

typedef struct {
    float x, y;
    float speed;
    float length;
} Raindrop;

Raindrop raindrops[MAX_RAINDROPS];
float rainAngle = 80.0f;
float rainSpeed = 25.0f;
float lightningAlpha = 0.0f;
int numActiveDrops = MAX_RAINDROPS * RAIN_INTENSITY;

void initRain() {
    for(int i=0; i<MAX_RAINDROPS; i++) {
        raindrops[i].x = rand() % (SCREEN_WIDTH + 2*RAIN_SPAWN_MARGIN) - RAIN_SPAWN_MARGIN;
        raindrops[i].y = rand() % (SCREEN_HEIGHT + RAIN_SPAWN_MARGIN) - RAIN_SPAWN_MARGIN;
        raindrops[i].speed = 15.0f + rand()%15;
        raindrops[i].length = 15.0f + rand()%20;
    }
}

void updateRain() {

    float maxHorizontalOffset = SCREEN_HEIGHT * tan(fabs(degToRad(90 - rainAngle))) * 1.5;

    if(rand()%100 == 0) {
        rainAngle += (rand()%20 - 10) * 0.3;
        rainAngle = fmax(60, fmin(100, rainAngle));
        rainSpeed = 20 + rand()%15;
    }
    
    float angleRad = degToRad(rainAngle);
    float dx = cos(angleRad);
    float dy = sin(angleRad);

    for(int i=0; i<numActiveDrops; i++) {
        raindrops[i].x += dx * rainSpeed;
        raindrops[i].y += dy * rainSpeed;

        if(raindrops[i].y > SCREEN_HEIGHT + 100 || 
           raindrops[i].x < -RAIN_SPAWN_MARGIN || 
           raindrops[i].x > SCREEN_WIDTH + RAIN_SPAWN_MARGIN) {
            float spawnX = rand() % (SCREEN_WIDTH + 2*RAIN_SPAWN_MARGIN) - RAIN_SPAWN_MARGIN;
            float spawnY = -rand()%100 - maxHorizontalOffset;
            
            float angleOffset = tan(degToRad(90 - rainAngle)) * spawnY;
            raindrops[i].x = spawnX + angleOffset;
            raindrops[i].y = spawnY;
            raindrops[i].speed = 15.0f + rand()%15;
        }
    }

    if(lightningAlpha <= 0.0f && (float)rand()/RAND_MAX < LIGHTNING_CHANCE) {
        lightningAlpha = 0.7f;
    } else if(lightningAlpha > 0.0f) {
        lightningAlpha -= 0.05f;
    }
}

void drawRain() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    glColor4f(0.6f, 0.7f, 1.0f, 0.4f);
    glBegin(GL_LINES);
    for(int i=0; i<numActiveDrops; i++) {
        float endX = raindrops[i].x - cos(degToRad(rainAngle)) * raindrops[i].length;
        float endY = raindrops[i].y - sin(degToRad(rainAngle)) * raindrops[i].length;
        glVertex2f(raindrops[i].x, raindrops[i].y);
        glVertex2f(endX, endY);
    }
    glEnd();
    if(lightningAlpha > 0) {
        glColor4f(1.0f, 1.0f, 1.0f, lightningAlpha);
        glBegin(GL_QUADS);
        glVertex2f(0, 0);
        glVertex2f(SCREEN_WIDTH, 0);
        glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
        glVertex2f(0, SCREEN_HEIGHT);
        glEnd();
    }
    
    glDisable(GL_BLEND);
}   


void drawMenuBackground() {
    static float texOffset = 0.0f;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,menuBackgroundTexture);
    glColor4f(0.5f, 0.5f, 0.5f, 0.8f);
    glBegin(GL_QUADS);
    glTexCoord2f(texOffset, texOffset); glVertex2f(0, 0);
    glTexCoord2f(1.0+texOffset, texOffset); glVertex2f(SCREEN_WIDTH, 0);
    glTexCoord2f(1.0+texOffset, 1.0+texOffset); glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
    glTexCoord2f(texOffset, 1.0+texOffset); glVertex2f(0, SCREEN_HEIGHT);
    glEnd();
    glDisable(GL_TEXTURE_2D);


    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    glColor4f(0.0f, 0.0f, 0.0f, 0.8f);
    glVertex2f(0, 0);
    glVertex2f(SCREEN_WIDTH, 0);
    glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
    glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
    glVertex2f(0, SCREEN_HEIGHT);
    glEnd();
    glDisable(GL_BLEND);
}

void drawMenuParticles() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPointSize(2.0);
    glBegin(GL_POINTS);
    for(int i = 0; i < NUM_MENU_PARTICLES; i++) {
        float alpha = (menuParticles[i].life / menuParticles[i].maxLife) * 0.3f;
        glColor4f(0.3f, 0.0f, 0.0f, alpha);
        glVertex2f(menuParticles[i].x, menuParticles[i].y);
    }
    glEnd();
    glDisable(GL_BLEND);
}

void drawTitle() {
    static float flickerTimer = 0.0f;
    flickerTimer += 0.05f;
    float flicker = 0.9f + 0.1f * sin(flickerTimer);
    
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, titleTextTexture);
    glColor4f(1.0f, 0.2f, 0.2f, flicker);
    float scale = 1.0f + 0.02f * sin(menuPulse);
    
    glPushMatrix();
    glTranslatef(SCREEN_WIDTH/2, SCREEN_HEIGHT/3, 0);
    glScalef(scale, scale, 1.0);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(-400, -100);
    glTexCoord2f(1, 0); glVertex2f(400, -100);
    glTexCoord2f(1, 1); glVertex2f(400, 100);
    glTexCoord2f(0, 1); glVertex2f(-400, 100);
    glEnd();
    glPopMatrix();
    glDisable(GL_TEXTURE_2D);
}


void drawMenuButtons() {
    menuPulse += PULSE_SPEED;
    if(menuPulse > 2*M_PI) menuPulse -= 2*M_PI;

    float pulse = 1.0f + 0.05f * sin(menuPulse);
    float buttonAlpha = 0.8f + 0.2f * sin(menuPulse);
    
    if(hoverStart) {
        pulse = 1.1f + 0.1f * sin(menuPulse*2);
        buttonAlpha = 1.0f;
    }
    
    glPushMatrix();
    glTranslatef(startButton.x + startButton.width/2, startButton.y + startButton.height/2, 0);
    glScalef(pulse, pulse, 1.0);
    
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glColor4f(0.8f, 0.0f, 0.0f, 0.3f * buttonAlpha);
    glutSolidSphere(120, 32, 32);
    glDisable(GL_BLEND);

    glColor4f(0.8f, 0.1f, 0.1f, buttonAlpha);
    drawText(-50, -10, "DESCEND");
    glPopMatrix();

    pulse = 1.0f + 0.05f * sin(menuPulse + M_PI);
    buttonAlpha = 0.8f + 0.2f * sin(menuPulse + M_PI);
    
    if(hoverQuit) {
        pulse = 1.1f + 0.1f * sin(menuPulse*2 + M_PI);
        buttonAlpha = 1.0f;
    }
    
    glPushMatrix();
    glTranslatef(quitButton.x + quitButton.width/2, quitButton.y + quitButton.height/2, 0);
    glScalef(pulse, pulse, 1.0);
    
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glColor4f(0.2f, 0.0f, 0.0f, 0.3f * buttonAlpha);
    glutSolidSphere(120, 32, 32);
    glDisable(GL_BLEND);

    glColor4f(0.4f, 0.0f, 0.0f, buttonAlpha);
    drawText(-40, -10, "TURN BACK");
    glPopMatrix();
}

void displayStory() {
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, SCREEN_WIDTH, SCREEN_HEIGHT, 0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // Black background
    glColor3f(0.0f, 0.0f, 0.0f);
    glBegin(GL_QUADS);
    glVertex2f(0, 0);
    glVertex2f(SCREEN_WIDTH, 0);
    glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
    glVertex2f(0, SCREEN_HEIGHT);
    glEnd();

    GLuint currentTime = glutGet(GLUT_ELAPSED_TIME);
    float elapsed = (currentTime - storyStartTime) / 1000.0f;

    switch (storyFadeState) {
        case FADE_IN:
            storyFadeAlpha = fmin(elapsed / 1.0f, 1.0f); //1-second fade-in
            if (storyFadeAlpha >= 1.0f) {
                storyFadeState = DISPLAY;
                storyStartTime = currentTime;
            }
            break;
        case DISPLAY:
            if (elapsed >= 3.0f) { //3-second display
                storyFadeState = FADE_OUT;
                storyStartTime = currentTime;
            }
            break;
        case FADE_OUT:
            storyFadeAlpha = fmax(1.0f - (elapsed / 1.0f), 0.0f);
            if (storyFadeAlpha <= 0.0f) {
                currentStoryScreen++;
                if (currentStoryScreen >= numStoryScreens) {
                    gameState = IN_GAME;
                    isFadingIn = 1;
                    fadeStartTime = glutGet(GLUT_ELAPSED_TIME);
                    glutSetCursor(GLUT_CURSOR_NONE);
                    glutWarpPointer(CENTER_X, CENTER_Y);
                    PlaySound("sounds/start.wav", NULL, SND_ASYNC | SND_FILENAME);
                    return;
                } else {
                    storyFadeState = FADE_IN;
                    storyStartTime = currentTime;
                }
            }
            break;
    }

    const char** currentScreen = storyTexts[currentStoryScreen];
    int lineHeight = 40;
    int numLines = 0;
    while (currentScreen[numLines] != NULL) numLines++;
    
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, storyFadeAlpha);
    for (int i = 0; currentScreen[i] != NULL; i++) {
        const char* line = currentScreen[i];
        int textWidth = 0;
        for (const char* c = line; *c != '\0'; c++) {
            textWidth += glutBitmapWidth(GLUT_BITMAP_TIMES_ROMAN_24, *c);
        }
        int x = (SCREEN_WIDTH - textWidth) / 2;
        int y = SCREEN_HEIGHT/2 - (numLines * lineHeight)/2 + i*lineHeight;
        glRasterPos2i(x, y);
        for (const char* c = line; *c != '\0'; c++) {
            glutBitmapCharacter(GLUT_BITMAP_TIMES_ROMAN_24, *c);
        }
    }
    glDisable(GL_BLEND);

    glutSwapBuffers();
}

void displayMenu() {
    updateMenuParticles();
    updateRain();  
    glClear(GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, SCREEN_WIDTH, SCREEN_HEIGHT, 0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    drawMenuBackground();
    drawRain();
    drawMenuParticles();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    drawTitle();
    glDisable(GL_BLEND);
    drawMenuButtons();

    if (menuFadeOut) {
        GLuint currentTime = glutGet(GLUT_ELAPSED_TIME);
        float elapsed = (currentTime - menuFadeOutStartTime) / 1000.0f;
        menuFadeOutAlpha = fmin(elapsed / 1.0f, 1.0f); // 1-second fade-out

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.0f, 0.0f, 0.0f, menuFadeOutAlpha);
        glBegin(GL_QUADS);
            glVertex2f(0, 0);
            glVertex2f(SCREEN_WIDTH, 0);
            glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
            glVertex2f(0, SCREEN_HEIGHT);
        glEnd();
        glDisable(GL_BLEND);

        if (menuFadeOutAlpha >= 1.0f) {
            menuFadeOut = 0;
            gameState = STORY;
            currentStoryScreen = 0;
            storyFadeState = FADE_IN;
            storyStartTime = glutGet(GLUT_ELAPSED_TIME);
        }
    }

    glutSwapBuffers();
}


void loadPortalTextures() {
    char filename[256];
    for (int i = 0; i < NUM_PORTAL_FRAMES; i++) {
        sprintf(filename, "textures/no_bg_portal_%d.png", i);
        int width, height, channels;
        unsigned char *data = stbi_load(filename, &width, &height, &channels, 0);
        if (data) {
            glGenTextures(1, &portalTextures[i]);
            glBindTexture(GL_TEXTURE_2D, portalTextures[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16.0f);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            if (channels == 4) {
                gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
            } else {
                gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, width, height, GL_RGB, GL_UNSIGNED_BYTE, data);
            }
            stbi_image_free(data);
        } else {
            printf("Failed to load portal texture: %s\n", stbi_failure_reason());
        }
    }
}



void placePortals() {
    int portalCount = 0;
    int startX = 1, startY = 0;
    int endX = MAP_WIDTH - 2, endY = MAP_HEIGHT - 1;

    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if ((x == startX && y == startY) || (x == endX && y == endY)) {
                continue;
            }

            if (MAP[x][y] == 0) {
                int openNeighbors = 0;
                if (x > 0 && MAP[x-1][y] == 0) openNeighbors++;
                if (x < MAP_WIDTH-1 && MAP[x+1][y] == 0) openNeighbors++;
                if (y > 0 && MAP[x][y-1] == 0) openNeighbors++;
                if (y < MAP_HEIGHT-1 && MAP[x][y+1] == 0) openNeighbors++;
                
                if (openNeighbors == 1) {
                    portals[portalCount].x = x * 500 + 250;
                    portals[portalCount].y = y * 500 + 250;
                    portals[portalCount].textureIndex = 0;
                    portals[portalCount].frameCounter = 0;
                    portalCount++;
                    if (portalCount >= NUM_PORTALS) return;
                }
            }
        }
    }
}


void displayPortals(float *zBuffer) {
    for (int i = 0; i < NUM_PORTALS; i++) {
        double dx = portals[i].x - PLAYER_POS_X;
        double dy = portals[i].y - PLAYER_POS_Y;
        double distance = sqrt(dx * dx + dy * dy);

        double portalAngle = atan2(dy, dx) - degToRad(PLAYER_DIR);
        while(portalAngle > M_PI) portalAngle -= 2 * M_PI;
        while(portalAngle < -M_PI) portalAngle += 2 * M_PI;

        if (fabs(portalAngle) > degToRad(FOV) / 2)
            continue;

        double spriteHeight = (SCREEN_HEIGHT * 500) / distance;
        double spriteWidth = spriteHeight;

        double screenX = (SCREEN_WIDTH / 2) + tan(portalAngle) * (SCREEN_WIDTH / (2 * tan(degToRad(FOV) / 2)));
        double spriteXStart = screenX - spriteWidth / 2;
        double spriteXEnd = screenX + spriteWidth / 2;
        double spriteYStart = (SCREEN_HEIGHT - spriteHeight) / 2 + verticalOffset;
        double spriteYEnd = spriteYStart + spriteHeight;

        int startX = (int)fmax(spriteXStart, 0);
        int endX   = (int)fmin(spriteXEnd, SCREEN_WIDTH);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, portalTextures[portals[i].textureIndex]);
        glColor3f(1.0, 1.0, 1.0);
        glBegin(GL_QUADS);
        for (int x = startX; x < endX; x++) {
            if (distance < zBuffer[x]) {
                double texX = (x - spriteXStart) / spriteWidth;
                glTexCoord2f(texX, 0.0);     
                glVertex2f(x, spriteYStart);
                glTexCoord2f(texX, 1.0);     
                glVertex2f(x, spriteYEnd);
                glTexCoord2f(texX + (1.0 / spriteWidth), 1.0); glVertex2f(x+1, spriteYEnd);
                glTexCoord2f(texX + (1.0 / spriteWidth), 0.0); glVertex2f(x+1, spriteYStart);
            }
        }
        glEnd();
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);

        portals[i].frameCounter++;
        if (portals[i].frameCounter >= 10) {
            portals[i].frameCounter = 0;
            portals[i].textureIndex = (portals[i].textureIndex + 1) % NUM_PORTAL_FRAMES;
        }
    }
}

void checkPortalCollision() {
    for (int i = 0; i < NUM_PORTALS; i++) {
        double dx = PLAYER_POS_X - portals[i].x;
        double dy = PLAYER_POS_Y - portals[i].y;
        double distance = sqrt(dx * dx + dy * dy);

        if (distance < 50.0) {
            int newX, newY;
            do {
                newX = rand() % MAP_WIDTH;
                newY = rand() % MAP_HEIGHT;
            } while (MAP[newX][newY] != 0);

            PLAYER_POS_X = newX * 500 + 250;
            PLAYER_POS_Y = newY * 500 + 250;
            PlaySound("sounds/teleport.wav", NULL, SND_ASYNC | SND_FILENAME);
            break;
        }
    }
}


void generateNoiseTexture() {
    unsigned char noiseData[SCREEN_WIDTH * SCREEN_HEIGHT];
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++) {
        noiseData[i] = rand() % 256;
    }

    glGenTextures(1, &noiseTextureID);
    glBindTexture(GL_TEXTURE_2D, noiseTextureID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, SCREEN_WIDTH, SCREEN_HEIGHT, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, noiseData);
}


double calculateDistance(double x1, double y1, double x2, double y2) {
    return sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1));
}

void generateNoiseTextures() {
    unsigned char* noiseData = malloc(SCREEN_WIDTH * SCREEN_HEIGHT);
    for(int i = 0; i < NUM_NOISE_TEXTURES; i++) {
        for(int j = 0; j < SCREEN_WIDTH * SCREEN_HEIGHT; j++) {
            noiseData[j] = rand() % 256;
        }
        glGenTextures(1, &noiseTextures[i]);
        glBindTexture(GL_TEXTURE_2D, noiseTextures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, SCREEN_WIDTH, SCREEN_HEIGHT, 0, 
                    GL_LUMINANCE, GL_UNSIGNED_BYTE, noiseData);
    }
    
    free(noiseData);
}

void displayStaticEffect() {
    double dx = enemy.x - PLAYER_POS_X;
    double dy = enemy.y - PLAYER_POS_Y;
    double distance = sqrt(dx*dx + dy*dy);
    
    if(distance > MAX_STATIC_DISTANCE) return;
    double intensity = (1.0 - (distance / MAX_STATIC_DISTANCE)) * 0.7;
    intensity *= 0.8 + 0.2 * sin(glutGet(GLUT_ELAPSED_TIME) * 0.01);
    frameCounter++;
    if(frameCounter % NOISE_FRAME_DELAY == 0) {
        currentNoiseTexture = (currentNoiseTexture + 1) % NUM_NOISE_TEXTURES;
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, noiseTextures[currentNoiseTexture]);

    glColor4f(1.0, 1.0, 1.0, intensity);
    glBegin(GL_QUADS);
        glTexCoord2f(0.0, 0.0); glVertex2f(0, 0);
        glTexCoord2f(1.0, 0.0); glVertex2f(SCREEN_WIDTH, 0);
        glTexCoord2f(1.0, 1.0); glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
        glTexCoord2f(0.0, 1.0); glVertex2f(0, SCREEN_HEIGHT);
    glEnd();

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
}




void playAmbienceAsync(void* param) {

    MCI_OPEN_PARMS openParms[NUM_BUFFERS] = {0};
    DWORD devices[NUM_BUFFERS];
    const char* aliases[NUM_BUFFERS] = {"ambient0", "ambient1"};
    int currentBuffer = 0;

    for (int i = 0; i < NUM_BUFFERS; i++) {
        openParms[i].lpstrDeviceType = "waveaudio";
        openParms[i].lpstrElementName = "sounds/ambienceLower.wav";
        openParms[i].lpstrAlias = aliases[i];
        mciSendCommand(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_OPEN_TYPE | MCI_OPEN_ALIAS, (DWORD_PTR)&openParms[i]);
        devices[i] = openParms[i].wDeviceID;
    }

    for (int i = 0; i < NUM_BUFFERS; i++) {
        char volCmd[128];
        sprintf(volCmd, "setaudio %s volume to %d", aliases[i], 1000);
        mciSendString(volCmd, NULL, 0, NULL);
        mciSendCommand(devices[i], MCI_STOP, 0, 0);
    }

    while (1) {
        WaitForSingleObject(soundMutex, INFINITE);
        int shouldWalk = isWalking;
        ReleaseMutex(soundMutex);

        if (gameState == IN_GAME) {
            MCI_STATUS_PARMS modeStatus = { .dwItem = MCI_STATUS_MODE };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&modeStatus);
            if (modeStatus.dwReturn != MCI_MODE_PLAY) {
                mciSendCommand(devices[currentBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                mciSendCommand(devices[currentBuffer], MCI_PLAY, 0, 0);
            }

            MCI_STATUS_PARMS posStatus = { .dwItem = MCI_STATUS_POSITION };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&posStatus);
            DWORD currentPos = posStatus.dwReturn;

            MCI_STATUS_PARMS lenStatus = { .dwItem = MCI_STATUS_LENGTH };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&lenStatus);
            DWORD length = lenStatus.dwReturn;

            DWORD timeLeft = (length > currentPos) ? (length - currentPos) : 0;
            if (timeLeft <= 100) {
                int nextBuffer = (currentBuffer + 1) % NUM_BUFFERS;
                MCI_STATUS_PARMS nextModeStatus = { .dwItem = MCI_STATUS_MODE };
                mciSendCommand(devices[nextBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&nextModeStatus);
                if (nextModeStatus.dwReturn != MCI_MODE_PLAY) {
                    mciSendCommand(devices[nextBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                    mciSendCommand(devices[nextBuffer], MCI_PLAY, 0, 0);
                }
                double fadeFactor = (double)timeLeft / 100;
                if (fadeFactor < 0) fadeFactor = 0;
                int currentVolume = (int)(fadeFactor * 1000);
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], currentVolume);
                mciSendString(volCmd, NULL, 0, NULL);
                int nextVolume = (int)((1.0 - fadeFactor) * 1000);
                char volCmd2[128];
                sprintf(volCmd2, "setaudio %s volume to %d", aliases[nextBuffer], nextVolume);
                mciSendString(volCmd2, NULL, 0, NULL);
                if (timeLeft == 0) {
                    currentBuffer = nextBuffer;
                }
            } else {
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], 1000);
                mciSendString(volCmd, NULL, 0, NULL);
            }
        } else {
            mciSendCommand(devices[0], MCI_STOP, 0, 0);
            mciSendCommand(devices[1], MCI_STOP, 0, 0);
        }
        Sleep(10);
    }

    for (int i = 0; i < NUM_BUFFERS; i++) {
        mciSendCommand(devices[i], MCI_CLOSE, 0, 0);
    }
}

void playMenuAsync(void* param) {

    MCI_OPEN_PARMS openParms[NUM_BUFFERS] = {0};
    DWORD devices[NUM_BUFFERS];
    const char* aliases[NUM_BUFFERS] = {"menu0", "menu1"};
    int currentBuffer = 0;

    for (int i = 0; i < NUM_BUFFERS; i++) {
        openParms[i].lpstrDeviceType = "waveaudio";
        openParms[i].lpstrElementName = "sounds/menu.wav";
        openParms[i].lpstrAlias = aliases[i];
        mciSendCommand(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_OPEN_TYPE | MCI_OPEN_ALIAS, (DWORD_PTR)&openParms[i]);
        devices[i] = openParms[i].wDeviceID;
    }

    for (int i = 0; i < NUM_BUFFERS; i++) {
        char volCmd[128];
        sprintf(volCmd, "setaudio %s volume to %d", aliases[i], 1000);
        mciSendString(volCmd, NULL, 0, NULL);
        mciSendCommand(devices[i], MCI_STOP, 0, 0);
    }

    while (1) {
        WaitForSingleObject(soundMutex, INFINITE);
        int shouldWalk = isWalking;
        ReleaseMutex(soundMutex);

        if (gameState == MENU || gameState == STORY) {
            MCI_STATUS_PARMS modeStatus = { .dwItem = MCI_STATUS_MODE };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&modeStatus);
            if (modeStatus.dwReturn != MCI_MODE_PLAY) {
                mciSendCommand(devices[currentBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                mciSendCommand(devices[currentBuffer], MCI_PLAY, 0, 0);
            }

            MCI_STATUS_PARMS posStatus = { .dwItem = MCI_STATUS_POSITION };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&posStatus);
            DWORD currentPos = posStatus.dwReturn;

            MCI_STATUS_PARMS lenStatus = { .dwItem = MCI_STATUS_LENGTH };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&lenStatus);
            DWORD length = lenStatus.dwReturn;

            DWORD timeLeft = (length > currentPos) ? (length - currentPos) : 0;
            if (timeLeft <= 100) {
                int nextBuffer = (currentBuffer + 1) % NUM_BUFFERS;
                MCI_STATUS_PARMS nextModeStatus = { .dwItem = MCI_STATUS_MODE };
                mciSendCommand(devices[nextBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&nextModeStatus);
                if (nextModeStatus.dwReturn != MCI_MODE_PLAY) {
                    mciSendCommand(devices[nextBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                    mciSendCommand(devices[nextBuffer], MCI_PLAY, 0, 0);
                }
                double fadeFactor = (double)timeLeft / 100;
                if (fadeFactor < 0) fadeFactor = 0;
                int currentVolume = (int)(fadeFactor * 1000);
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], currentVolume);
                mciSendString(volCmd, NULL, 0, NULL);
                int nextVolume = (int)((1.0 - fadeFactor) * 1000);
                char volCmd2[128];
                sprintf(volCmd2, "setaudio %s volume to %d", aliases[nextBuffer], nextVolume);
                mciSendString(volCmd2, NULL, 0, NULL);
                if (timeLeft == 0) {
                    currentBuffer = nextBuffer;
                }
            } else {
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], 1000);
                mciSendString(volCmd, NULL, 0, NULL);
            }
        } else {
            mciSendCommand(devices[0], MCI_STOP, 0, 0);
            mciSendCommand(devices[1], MCI_STOP, 0, 0);
        }
        Sleep(10);
    }

    for (int i = 0; i < NUM_BUFFERS; i++) {
        mciSendCommand(devices[i], MCI_CLOSE, 0, 0);
    }
}

void playWalkingAsync(void* param) {

    MCI_OPEN_PARMS openParms[NUM_BUFFERS] = {0};
    DWORD devices[NUM_BUFFERS];
    const char* aliases[NUM_BUFFERS] = {"walk0", "walk1"};
    int currentBuffer = 0;

    for (int i = 0; i < NUM_BUFFERS; i++) {
        openParms[i].lpstrDeviceType = "waveaudio";
        openParms[i].lpstrElementName = "sounds/running.wav";
        openParms[i].lpstrAlias = aliases[i];
        mciSendCommand(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_OPEN_TYPE | MCI_OPEN_ALIAS, (DWORD_PTR)&openParms[i]);
        devices[i] = openParms[i].wDeviceID;
    }

    for (int i = 0; i < NUM_BUFFERS; i++) {
        char volCmd[128];
        sprintf(volCmd, "setaudio %s volume to %d", aliases[i], 1000);
        mciSendString(volCmd, NULL, 0, NULL);
        mciSendCommand(devices[i], MCI_STOP, 0, 0);
    }

    while (1) {
        WaitForSingleObject(soundMutex, INFINITE);
        int shouldWalk = isWalking;
        ReleaseMutex(soundMutex);

        if (shouldWalk && gameState == IN_GAME) {
            MCI_STATUS_PARMS modeStatus = { .dwItem = MCI_STATUS_MODE };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&modeStatus);
            if (modeStatus.dwReturn != MCI_MODE_PLAY) {
                mciSendCommand(devices[currentBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                mciSendCommand(devices[currentBuffer], MCI_PLAY, 0, 0);
            }

            MCI_STATUS_PARMS posStatus = { .dwItem = MCI_STATUS_POSITION };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&posStatus);
            DWORD currentPos = posStatus.dwReturn;

            MCI_STATUS_PARMS lenStatus = { .dwItem = MCI_STATUS_LENGTH };
            mciSendCommand(devices[currentBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&lenStatus);
            DWORD length = lenStatus.dwReturn;

            DWORD timeLeft = (length > currentPos) ? (length - currentPos) : 0;

            if (timeLeft <= 100) {
                int nextBuffer = (currentBuffer + 1) % NUM_BUFFERS;
                MCI_STATUS_PARMS nextModeStatus = { .dwItem = MCI_STATUS_MODE };
                mciSendCommand(devices[nextBuffer], MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&nextModeStatus);
                if (nextModeStatus.dwReturn != MCI_MODE_PLAY) {
                    mciSendCommand(devices[nextBuffer], MCI_SEEK, MCI_SEEK_TO_START, 0);
                    mciSendCommand(devices[nextBuffer], MCI_PLAY, 0, 0);
                }
                double fadeFactor = (double)timeLeft / 100;
                if (fadeFactor < 0) fadeFactor = 0;

                int currentVolume = (int)(fadeFactor * 1000);
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], currentVolume);
                mciSendString(volCmd, NULL, 0, NULL);

                int nextVolume = (int)((1.0 - fadeFactor) * 1000);
                char volCmd2[128];
                sprintf(volCmd2, "setaudio %s volume to %d", aliases[nextBuffer], nextVolume);
                mciSendString(volCmd2, NULL, 0, NULL);

                if (timeLeft == 0) {
                    currentBuffer = nextBuffer;
                }
            } else {
                char volCmd[128];
                sprintf(volCmd, "setaudio %s volume to %d", aliases[currentBuffer], 1000);
                mciSendString(volCmd, NULL, 0, NULL);
            }
        } else {
            mciSendCommand(devices[0], MCI_STOP, 0, 0);
            mciSendCommand(devices[1], MCI_STOP, 0, 0);
        }
        Sleep(10);
    }
    for (int i = 0; i < NUM_BUFFERS; i++) {
        mciSendCommand(devices[i], MCI_CLOSE, 0, 0);
    }
}

void cleanupSounds() {
    WaitForSingleObject(soundMutex, INFINITE);
    isAmbientActive = 0;
    ReleaseMutex(soundMutex);
    Sleep(200);
    mciSendString("close all", NULL, 0, NULL);
    glDeleteTextures(NUM_NOISE_TEXTURES, noiseTextures);
}

void playMultipleSounds() {
    soundMutex = CreateMutex(NULL, FALSE, NULL);
    _beginthread(playMenuAsync, 0, NULL);
    _beginthread(playAmbienceAsync, 0, NULL);
    _beginthread(playWalkingAsync, 0, NULL);
    atexit(cleanupSounds);
}

void loadTexture(const char *filename) {
    int width, height, channels;
    unsigned char *data = stbi_load(filename, &width, &height, &channels, 0);
    if (data) {
        glGenTextures(1, &textureID);
        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16.0f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        if (channels == 4) {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        } else {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, width, height, GL_RGB, GL_UNSIGNED_BYTE, data);
        }

        stbi_image_free(data);
    } else {
        printf("Failed to load texture: %s\n", stbi_failure_reason());
    }
}

void loadEnemyTexture(const char *filename) {
    int width, height, channels;
    unsigned char *data = stbi_load(filename, &width, &height, &channels, 0);
    if (data) {
        glGenTextures(1, &enemyTextureID);
        glBindTexture(GL_TEXTURE_2D, enemyTextureID);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 16.0f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        if (channels == 4) {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        } else {
            gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, width, height, GL_RGB, GL_UNSIGNED_BYTE, data);
        }

        stbi_image_free(data);
    } else {
        printf("Failed to load enemy texture: %s\n", stbi_failure_reason());
    }
}

ray initRay(double x, double y, double len, double radianDirection){
    ray newRay;
    newRay.startX = x;
    newRay.startY = y;
    newRay.length = len;
    newRay.radDir = radianDirection;
    return newRay;
}

int isWall(double x, double y) {
    double mapX = (x / 500);
    double mapY = (y / 500);
    if (mapX >= 0 && mapX < MAP_WIDTH && mapY >= 0 && mapY < MAP_HEIGHT) {
        return MAP[(int)mapX][(int)mapY] == 1;
    }
    return 0;
}

void generateMaze(int x, int y) {
    int dirs[4][2] = { {0,1}, {0,-1}, {-1,0}, {1,0} };
    for (int i = 0; i < 4; i++) {
        int r = rand() % 4;
        int temp0 = dirs[i][0];
        int temp1 = dirs[i][1];
        dirs[i][0] = dirs[r][0];
        dirs[i][1] = dirs[r][1];
        dirs[r][0] = temp0;
        dirs[r][1] = temp1;
    }
    for (int i = 0; i < 4; i++) {
        int dx = dirs[i][0];
        int dy = dirs[i][1];
        int nx = x + dx * 2;
        int ny = y + dy * 2;
        if (nx >= 0 && nx < MAP_WIDTH && ny >= 0 && ny < MAP_HEIGHT && MAP[nx][ny] == 1) {
            MAP[x + dx][y + dy] = 0;
            MAP[nx][ny] = 0;
            generateMaze(nx, ny);
        }
    }
}

void generateMap() {
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            MAP[x][y] = 1;
        }
    }
    MAP[1][1] = 0;
    generateMaze(1, 1);
    MAP[1][0] = 0;
    MAP[MAP_WIDTH-2][MAP_HEIGHT-1] = 0;
    PLAYER_POS_X = 1 * 500 + 250;
    PLAYER_POS_Y = 0 * 500 + 250;
}

void generateRays() {
    double dirAngle = degToRad(PLAYER_DIR);
    double dirX = cos(dirAngle);
    double dirY = sin(dirAngle);
    double fovRad = degToRad(FOV) / 2.0;
    double planeX = -dirY * tan(fovRad);
    double planeY = dirX * tan(fovRad);

    for (int i = 0; i < NUM_RAYS; i++) {
        double cameraX = 2.0 * i / NUM_RAYS - 1.0;
        double rayDirX = dirX + planeX * cameraX;
        double rayDirY = dirY + planeY * cameraX;
        rays[i] = initRay(PLAYER_POS_X, PLAYER_POS_Y, DEFAULT_LENGTH, atan2(rayDirY, rayDirX));
    }
}

void castRay(ray* r) {
    double rayDirX = cos(r->radDir);
    double rayDirY = sin(r->radDir);
    
    int mapX = (int)(r->startX / 500);
    int mapY = (int)(r->startY / 500);
    
    double sideDistX, sideDistY;
    double deltaDistX = fabs(1 / rayDirX);
    double deltaDistY = fabs(1 / rayDirY);
    double perpWallDist;
    
    int stepX;
    int stepY;
    int hit = 0;
    int side;

    if (rayDirX < 0) {
        stepX = -1;
        sideDistX = (r->startX / 500 - mapX) * deltaDistX;
    } else {
        stepX = 1;
        sideDistX = (mapX + 1.0 - r->startX / 500) * deltaDistX;
    }
    
    if (rayDirY < 0) {
        stepY = -1;
        sideDistY = (r->startY / 500 - mapY) * deltaDistY;
    } else {
        stepY = 1;
        sideDistY = (mapY + 1.0 - r->startY / 500) * deltaDistY;
    }

    while (!hit) {
        if (sideDistX < sideDistY) {
            sideDistX += deltaDistX;
            mapX += stepX;
            side = 0;
        } else {
            sideDistY += deltaDistY;
            mapY += stepY;
            side = 1;
        }
        if (MAP[mapX][mapY] > 0) { hit = 1; }
    }

    if (side == 0) {
        perpWallDist = (mapX - r->startX / 500 + (1 - stepX) / 2) / rayDirX;
    } else {
        perpWallDist = (mapY - r->startY / 500 + (1 - stepY) / 2) / rayDirY;
    }
    double originalPerp = perpWallDist;
    perpWallDist = perpWallDist * cos(r->radDir - degToRad(PLAYER_DIR));
    double hitWorldX = r->startX + cos(r->radDir) * originalPerp * 500;
    double hitWorldY = r->startY + sin(r->radDir) * originalPerp * 500;
    
    double wallX;
    if (side == 0) {
        wallX = fmod(hitWorldY, 500.0) / 500.0;
    } else {
        wallX = fmod(hitWorldX, 500.0) / 500.0;
    }
    
    r->length = perpWallDist * 500;
    r->side = side;
    r->wallX = wallX;
    r->hitX = mapX;
    r->hitY = mapY;
}

void displayEnemy(float *zBuffer) {
    double dx = enemy.x - PLAYER_POS_X;
    double dy = enemy.y - PLAYER_POS_Y;
    double distance = sqrt(dx * dx + dy * dy);

    double enemyAngle = atan2(dy, dx) - degToRad(PLAYER_DIR);
    while(enemyAngle > M_PI) enemyAngle -= 2 * M_PI;
    while(enemyAngle < -M_PI) enemyAngle += 2 * M_PI;

    if (fabs(enemyAngle) > degToRad(FOV) / 2)
        return;

    double spriteHeight = (SCREEN_HEIGHT * 500) / distance;
    double spriteWidth = spriteHeight;

    double screenX = (SCREEN_WIDTH / 2) + tan(enemyAngle) * (SCREEN_WIDTH / (2 * tan(degToRad(FOV) / 2)));
    double spriteXStart = screenX - spriteWidth / 2;
    double spriteXEnd = screenX + spriteWidth / 2;
    double spriteYStart = (SCREEN_HEIGHT - spriteHeight) / 2 + verticalOffset;
    double spriteYEnd = spriteYStart + spriteHeight;

    int startX = (int)fmax(spriteXStart, 0);
    int endX   = (int)fmin(spriteXEnd, SCREEN_WIDTH);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, enemyTextureID);
    glColor3f(1.0, 1.0, 1.0);
    glBegin(GL_QUADS);
    for (int x = startX; x < endX; x++) {
        if (distance < zBuffer[x]) {
            double texX = (x - spriteXStart) / spriteWidth;
            glTexCoord2f(texX, 0.0);     
            glVertex2f(x, spriteYStart);
            glTexCoord2f(texX, 1.0);     
            glVertex2f(x, spriteYEnd);
            glTexCoord2f(texX + (1.0 / spriteWidth), 1.0); glVertex2f(x+1, spriteYEnd);
            glTexCoord2f(texX + (1.0 / spriteWidth), 0.0); glVertex2f(x+1, spriteYStart);
        }
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
}

void displayMinimap() {
    float scale = MAP_WIDTH > MAP_HEIGHT ? 500.0 / MAP_WIDTH : 500.0 / MAP_HEIGHT;
    scale /= 2.0;
    float offsetX = SCREEN_WIDTH - MAP_WIDTH * scale - 20;
    float offsetY = SCREEN_HEIGHT - MAP_HEIGHT * scale - 20;

    glColor3f(0.2, 0.2, 0.2);
    glBegin(GL_QUADS);
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            if (MAP[x][y] == 1) {
                float flippedX = SCREEN_WIDTH - (offsetX + (x + 1) * scale);
                glVertex2f(flippedX, offsetY + y * scale);
                glVertex2f(flippedX + scale, offsetY + y * scale);
                glVertex2f(flippedX + scale, offsetY + (y + 1) * scale);
                glVertex2f(flippedX, offsetY + (y + 1) * scale);
            }
        }
    }
    glEnd();

    glColor3f(1.0, 0.0, 0.0);
    glBegin(GL_QUADS);
    float playerFlippedX = SCREEN_WIDTH - (offsetX + (PLAYER_POS_X / 500) * scale);
    glVertex2f(playerFlippedX - 2, offsetY + (PLAYER_POS_Y / 500) * scale - 2);
    glVertex2f(playerFlippedX + 2, offsetY + (PLAYER_POS_Y / 500) * scale - 2);
    glVertex2f(playerFlippedX + 2, offsetY + (PLAYER_POS_Y / 500) * scale + 2);
    glVertex2f(playerFlippedX - 2, offsetY + (PLAYER_POS_Y / 500) * scale + 2);
    glEnd();

    glColor3f(0.0, 0.0, 1.0);
    glBegin(GL_QUADS);
    float enemyFlippedX = SCREEN_WIDTH - (offsetX + (enemy.x / 500) * scale);
    glVertex2f(enemyFlippedX - 2, offsetY + (enemy.y / 500) * scale - 2);
    glVertex2f(enemyFlippedX + 2, offsetY + (enemy.y / 500) * scale - 2);
    glVertex2f(enemyFlippedX + 2, offsetY + (enemy.y / 500) * scale + 2);
    glVertex2f(enemyFlippedX - 2, offsetY + (enemy.y / 500) * scale + 2);
    glEnd();

    glColor3f(0.0, 1.0, 0.0);
    glBegin(GL_LINES);
    for (int i = 0; i < NUM_RAYS; i++) {
        double endX = rays[i].startX + rays[i].length * cos(rays[i].radDir);
        double endY = rays[i].startY + rays[i].length * sin(rays[i].radDir);
        float rayStartX = SCREEN_WIDTH - (offsetX + (PLAYER_POS_X / 500) * scale);
        float rayEndX = SCREEN_WIDTH - (offsetX + (endX / 500) * scale);
        glVertex2f(rayStartX, offsetY + (PLAYER_POS_Y / 500) * scale);
        glVertex2f(rayEndX, offsetY + (endY / 500) * scale);
    }
    glEnd();
}


float calculateLightIntensity(double distance, double angle) {

    double maxAngle = degToRad(FLASHLIGHT_ANGLE / 2);
    double angleFactor = fmax(0.0, 1.0 - fabs(angle) / maxAngle);
    double distanceFactor = fmax(0.0, 1.0 - distance / FLASHLIGHT_RANGE);
    float intensity = FLASHLIGHT_INTENSITY * angleFactor * distanceFactor;
    intensity = intensity * (1.0 - FLASHLIGHT_SOFTNESS) + FLASHLIGHT_SOFTNESS * intensity * intensity;
    //float flicker = 1.0 + 0.1 * sin(glutGet(GLUT_ELAPSED_TIME) * 0.01);
    //intensity *= flicker;   
    return intensity;
}

void createFlashlightMaskTexture() {
    const int TEX_SIZE = SCREEN_HEIGHT;
    unsigned char* data = malloc(TEX_SIZE * TEX_SIZE * 4);
    float center = TEX_SIZE / 2.0f;
    float radius = SCREEN_HEIGHT / 2.0f;
    float innerRadius = radius * 0.3f;
    float outerRadius = radius;

    for (int y = 0; y < TEX_SIZE; y++) {
        for (int x = 0; x < TEX_SIZE; x++) {
            float dx = x - center;
            float dy = y - center;
            float dist = sqrt(dx * dx + dy * dy);

            unsigned char alpha;
            if (dist < innerRadius) {
                alpha = 0;
            } else if (dist > outerRadius) {
                alpha = 255;
            } else {
                float t = (dist - innerRadius) / (outerRadius - innerRadius);
                t = t * t * (3 - 2 * t);
                alpha = (unsigned char)(t * 255);
            }

            int idx = (y * TEX_SIZE + x) * 4;
            data[idx]     = 0; 
            data[idx + 1] = 0;
            data[idx + 2] = 0; 
            data[idx + 3] = alpha;
        }
    }

    glGenTextures(1, &flashlightMaskTexture);
    glBindTexture(GL_TEXTURE_2D, flashlightMaskTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TEX_SIZE, TEX_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    free(data);
}


void drawFlashlightEffect() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, flashlightMaskTexture);

    glColor4f(0.0, 0.0, 0.0, 1.0);
    glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2f(0, 0);
        glTexCoord2f(1, 0); glVertex2f(SCREEN_WIDTH, 0);
        glTexCoord2f(1, 1); glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
        glTexCoord2f(0, 1); glVertex2f(0, SCREEN_HEIGHT);
    glEnd();

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
}


void displayRaycast() {
    glViewport(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, SCREEN_WIDTH, 0, SCREEN_HEIGHT);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glClear(GL_COLOR_BUFFER_BIT);
    if (isWalking) {
        walkBobbingOffset += walkBobbingSpeed;
        if (walkBobbingOffset > 2 * M_PI) {
            walkBobbingOffset -= 2 * M_PI;
        }
    } else {
        walkBobbingOffset = 0.0f;
    }

    verticalOffset = sin(walkBobbingOffset) * walkBobbingAmount;
    
    for (int y = 0; y < SCREEN_HEIGHT / 2; y++) {
        float brightness = 0;
        glColor3f(brightness * 0.5, brightness * 0.5, brightness * 0.5);
        glBegin(GL_LINES);
        glVertex2f(0, y + verticalOffset);
        glVertex2f(SCREEN_WIDTH, y + verticalOffset);
        glEnd();

        glColor3f(brightness * 0.3, brightness * 0.3, brightness * 0.3);
        glBegin(GL_LINES);
        glVertex2f(0, SCREEN_HEIGHT - y - 1 + verticalOffset);
        glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT - y - 1 + verticalOffset);
        glEnd();
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, textureID);

    static float zBuffer[SCREEN_WIDTH];
    float columnWidth = SCREEN_WIDTH / (float)NUM_RAYS;

    for (int i = 0; i < NUM_RAYS; i++) {
        ray currentRay = rays[i];
        if (currentRay.length <= 0) continue;

        double lineHeight = (SCREEN_HEIGHT * 500) / currentRay.length;
        double drawStart = -lineHeight / 2 + SCREEN_HEIGHT / 2 + verticalOffset;
        double drawEnd = lineHeight / 2 + SCREEN_HEIGHT / 2 + verticalOffset;

        float texX = currentRay.wallX - floor(currentRay.wallX);
        float wallBrightness = 1.0 - (currentRay.length / DEFAULT_LENGTH * 0.5);
        if (currentRay.side == 1) {
            wallBrightness *= 0.8;
        }
        double rayAngle = currentRay.radDir - degToRad(PLAYER_DIR);
        while (rayAngle > M_PI) rayAngle -= 2 * M_PI;
        while (rayAngle < -M_PI) rayAngle += 2 * M_PI;
        float lightIntensity = calculateLightIntensity(currentRay.length, rayAngle);
        float finalBrightness = wallBrightness * lightIntensity;

        glColor3f(finalBrightness, finalBrightness, finalBrightness);

        glBegin(GL_QUADS);
            glTexCoord2f(texX, 0.0); 
            glVertex2f(i * columnWidth, drawStart);
            glTexCoord2f(texX, 1.0); 
            glVertex2f(i * columnWidth, drawEnd);
            glTexCoord2f(texX + (1.0 / NUM_RAYS), 1.0); 
            glVertex2f((i + 1) * columnWidth, drawEnd);
            glTexCoord2f(texX + (1.0 / NUM_RAYS), 0.0); 
            glVertex2f((i + 1) * columnWidth, drawStart);
        glEnd();

        int startPixel = (int)round(i * columnWidth);
        int endPixel = (int)round((i + 1) * columnWidth);
        for (int x = startPixel; x < endPixel && x < SCREEN_WIDTH; x++) {
            zBuffer[x] = currentRay.length;
        }
    }
    
    glDisable(GL_TEXTURE_2D);
    displayPortals(zBuffer);
    displayEnemy(zBuffer);
    drawFlashlightEffect();
}


void display() {
    if (gameState == MENU) {
        displayMenu();
    } else if (gameState == STORY) {
        displayStory();
        glutSetCursor(GLUT_CURSOR_NONE);
    } else if (gameState == IN_GAME || gameState == PAUSE) {
        
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        displayRaycast();
        displayMinimap();
        displayStaticEffect();

        if(isFadingIn) {
            GLuint currentTime = glutGet(GLUT_ELAPSED_TIME);
            float elapsed = (currentTime - fadeStartTime)/1000.0f;
            fadeAlpha = 1.0f - elapsed/1.5f;
            
            if(fadeAlpha <= 0.0f) {
                fadeAlpha = 0.0f;
                isFadingIn = 0;
            }
            
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(0.0f, 0.0f, 0.0f, fadeAlpha);
            glBegin(GL_QUADS);
                glVertex2f(0, 0);
                glVertex2f(SCREEN_WIDTH, 0);
                glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
                glVertex2f(0, SCREEN_HEIGHT);
            glEnd();
            glDisable(GL_BLEND);
        }

        if (gameState == PAUSE) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
            glBegin(GL_QUADS);
                glVertex2f(0, 0);
                glVertex2f(SCREEN_WIDTH, 0);
                glVertex2f(SCREEN_WIDTH, SCREEN_HEIGHT);
                glVertex2f(0, SCREEN_HEIGHT);
            glEnd();

            glColor3f(1.0f, 1.0f, 1.0f);
            glRasterPos2f(SCREEN_WIDTH/2 - 50, SCREEN_HEIGHT/2);
            const char* text = "PAUSED";
            for (const char* c = text; *c != '\0'; c++) {
                glutBitmapCharacter(GLUT_BITMAP_TIMES_ROMAN_24, *c);
            }
            glDisable(GL_BLEND);
        }

        glutSwapBuffers();
    }
}


bool isValid(int x, int y) {
    return x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT && MAP[x][y] == 0;
}

bool findPath(int startX, int startY, int targetX, int targetY) {
    for (int i = 0; i < MAP_WIDTH; i++) {
        for (int j = 0; j < MAP_HEIGHT; j++) {
            pathGrid[i][j].visited = false;
            pathGrid[i][j].parent.x = -1;
            pathGrid[i][j].parent.y = -1;
        }
    }
    int dx[] = {-1, 1, 0, 0};
    int dy[] = {0, 0, -1, 1};
    Node queue[MAP_WIDTH * MAP_HEIGHT];
    int front = 0, rear = 0;
    queue[rear++] = (Node){startX, startY};
    pathGrid[startX][startY].visited = true;

    while (front < rear) {
        Node current = queue[front++];
        if (current.x == targetX && current.y == targetY) {
            return true;
        }
        for (int i = 0; i < 4; i++) {
            int nx = current.x + dx[i];
            int ny = current.y + dy[i];

            if (isValid(nx, ny)) {
                if (!pathGrid[nx][ny].visited) {
                    pathGrid[nx][ny].visited = true;
                    pathGrid[nx][ny].parent = current;
                    queue[rear++] = (Node){nx, ny};
                }
            }
        }
    }
    return false;
}

Node getNextMove(int startX, int startY, int targetX, int targetY) {
    if (!findPath(startX, startY, targetX, targetY)) {
        return (Node){startX, startY};
    }

    Node path[MAP_WIDTH * MAP_HEIGHT];
    int pathLength = 0;
    Node current = {targetX, targetY};

    while (current.x != startX || current.y != startY) {
        path[pathLength++] = current;
        current = pathGrid[current.x][current.y].parent;
    }

    if (pathLength > 1) {
        return path[pathLength - 2];
    } else {
        return (Node){startX, startY};
    }
}


void updateEnemyMovement() {
    double enemySpeed = MOVE_SPEED * 0.9;
    int enemyGridX = (int)(enemy.x / 500);
    int enemyGridY = (int)(enemy.y / 500);
    int playerGridX = (int)(PLAYER_POS_X / 500);
    int playerGridY = (int)(PLAYER_POS_Y / 500);
    Node nextMove = getNextMove(enemyGridX, enemyGridY, playerGridX, playerGridY);
    double targetX = nextMove.x * 500 + 250;
    double targetY = nextMove.y * 500 + 250;
    double dx = targetX - enemy.x;
    double dy = targetY - enemy.y;
    double dist = sqrt(dx * dx + dy * dy);

    if (dist > 1) {
        double dirX = dx / dist;
        double dirY = dy / dist;
        double newEnemyX = enemy.x + enemySpeed * dirX;
        double newEnemyY = enemy.y + enemySpeed * dirY;
        int newGridX = (int)(newEnemyX / 500);
        int newGridY = (int)(newEnemyY / 500);

        if (isValid(newGridX, newGridY)) {
            enemy.x = newEnemyX;
            enemy.y = newEnemyY;
        } else {
            newEnemyX = enemy.x + enemySpeed * dirX;
            newEnemyY = enemy.y;
            newGridX = (int)(newEnemyX / 500);
            newGridY = (int)(newEnemyY / 500);

            if (isValid(newGridX, newGridY)) {
                enemy.x = newEnemyX;
            }

            newEnemyX = enemy.x;
            newEnemyY = enemy.y + enemySpeed * dirY;
            newGridX = (int)(newEnemyX / 500);
            newGridY = (int)(newEnemyY / 500);

            if (isValid(newGridX, newGridY)) {
                enemy.y = newEnemyY;
            }
        }
    }
}


void keyboard(unsigned char key, int x, int y) {
    if(gameState == STORY) {
        if(key == 13) { 
            gameState = IN_GAME;
            isFadingIn = 1;
            fadeStartTime = glutGet(GLUT_ELAPSED_TIME);
            glutSetCursor(GLUT_CURSOR_NONE);
            glutWarpPointer(CENTER_X, CENTER_Y);
            PlaySound("sounds/start.wav", NULL, SND_ASYNC | SND_FILENAME);
        }
        return;
    }
    
    if (gameState == IN_GAME) {
        if (key == 'w') {
            MOVE_KEYS[0] = 1;
        }
        else if (key == 's') {
            MOVE_KEYS[1] = 1;
        }
        else if (key == 'a') {
            MOVE_KEYS[2] = 1;
        }
        else if (key == 'd') {
            MOVE_KEYS[3] = 1;
        }
        else if (key == 'f') {
            flashlightOn = !flashlightOn;
        }
    }

    if (key == 'p') {
        if (gameState == IN_GAME) {
            gameState = PAUSE;
            glutSetCursor(GLUT_CURSOR_LEFT_ARROW);
            setCursor("textures/cursor.cur");
            
            MOVE_KEYS[0] = MOVE_KEYS[1] = MOVE_KEYS[2] = MOVE_KEYS[3] = 0;
            isWalking = 0;
        } else if (gameState == PAUSE) {
            gameState = IN_GAME;
            glutSetCursor(GLUT_CURSOR_NONE);
            glutWarpPointer(CENTER_X, CENTER_Y);
        } else {
            //exit(0);
        }
    }
    if (key == 27) {
        exit(0);
    }
}

void keyboardUp(unsigned char key, int x, int y) {
    if (key == 'w') {
        MOVE_KEYS[0] = 0;
    }
    else if (key == 's') {
        MOVE_KEYS[1] = 0;
    }
    else if (key == 'a') {
        MOVE_KEYS[2] = 0;
    }
    else if (key == 'd') {
        MOVE_KEYS[3] = 0;
    }
}

void updateMovement() {
    if(gameState != IN_GAME){
        glutPostRedisplay();
        return;
    } 
    double radDir = degToRad(PLAYER_DIR);
    double newPlayerPosX = PLAYER_POS_X;
    double newPlayerPosY = PLAYER_POS_Y;
    double collisionOffset = 50.0;
    
    if (MOVE_KEYS[0]) {
        newPlayerPosX += MOVE_SPEED * cos(radDir);
        newPlayerPosY += MOVE_SPEED * sin(radDir);
        isWalking = 1;
    }
    if (MOVE_KEYS[1]) {
        newPlayerPosX -= MOVE_SPEED * cos(radDir);
        newPlayerPosY -= MOVE_SPEED * sin(radDir);
        isWalking = 1;
    }
    if (MOVE_KEYS[2]) {
        newPlayerPosX -= MOVE_SPEED * cos(radDir + M_PI / 2);
        newPlayerPosY -= MOVE_SPEED * sin(radDir + M_PI / 2);
        isWalking = 1;
    }
    if (MOVE_KEYS[3]) {
        newPlayerPosX += MOVE_SPEED * cos(radDir + M_PI / 2);
        newPlayerPosY += MOVE_SPEED * sin(radDir + M_PI / 2);
        isWalking = 1;
    }
    
    WaitForSingleObject(soundMutex, INFINITE);
    isWalking = MOVE_KEYS[0] || MOVE_KEYS[1] || MOVE_KEYS[2] || MOVE_KEYS[3];
    ReleaseMutex(soundMutex);
    double playerLeftX = newPlayerPosX - collisionOffset;
    double playerRightX = newPlayerPosX + collisionOffset;
    double playerY = PLAYER_POS_Y;
    int minMapX = (int)(playerLeftX / 500);
    int maxMapX = (int)(playerRightX / 500);
    int minMapY = (int)((playerY - collisionOffset) / 500);
    int maxMapY = (int)((playerY + collisionOffset) / 500);
    int canMoveX = 1;
    for (int x = minMapX; x <= maxMapX; x++) {
        for (int y = minMapY; y <= maxMapY; y++) {
            if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT) {
                if (MAP[x][y] == 1) {
                    canMoveX = 0;
                    break;
                }
            }
        }
        if (!canMoveX) break;
    }
    if (canMoveX && newPlayerPosX >= collisionOffset && newPlayerPosX <= (MAP_WIDTH * 500 - collisionOffset)) {
        PLAYER_POS_X = newPlayerPosX;
    }
    
    double playerBottomY = newPlayerPosY - collisionOffset;
    double playerTopY = newPlayerPosY + collisionOffset;
    double playerX = PLAYER_POS_X;
    minMapY = (int)(playerBottomY / 500);
    maxMapY = (int)(playerTopY / 500);
    minMapX = (int)((playerX - collisionOffset) / 500);
    maxMapX = (int)((playerX + collisionOffset) / 500);
    int canMoveY = 1;
    for (int x = minMapX; x <= maxMapX; x++) {
        for (int y = minMapY; y <= maxMapY; y++) {
            if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT) {
                if (MAP[x][y] == 1) {
                    canMoveY = 0;
                    break;
                }
            }
        }
        if (!canMoveY) break;
    }
    if (canMoveY && newPlayerPosY >= collisionOffset && newPlayerPosY <= (MAP_HEIGHT * 500 - collisionOffset)) {
        PLAYER_POS_Y = newPlayerPosY;
    }
    
    updateEnemyMovement();
    generateRays();
    for (int i = 0; i < NUM_RAYS; i++) {
        castRay(&rays[i]);
    }
    checkPortalCollision();
    glutPostRedisplay();
}


int prevHoverStart = 0;
int prevHoverQuit = 0;

void menuMouseMotion(int x, int y) {
    //setCursor("textures/cursor.cur");
    int newHoverStart = (x >= startButton.x && x <= startButton.x + startButton.width &&
                        y >= startButton.y && y <= startButton.y + startButton.height);
    int newHoverQuit = (x >= quitButton.x && x <= quitButton.x + quitButton.width &&
                       y >= quitButton.y && y <= quitButton.y + quitButton.height);

    if (newHoverStart && !prevHoverStart) {
        PlaySound("sounds/hover.wav", NULL, SND_ASYNC | SND_FILENAME);
    }
    if (newHoverQuit && !prevHoverQuit) {
        PlaySound("sounds/hover.wav", NULL, SND_ASYNC | SND_FILENAME);
    }

    hoverStart = newHoverStart;
    hoverQuit = newHoverQuit;
    
    prevHoverStart = newHoverStart;
    prevHoverQuit = newHoverQuit;

    glutPostRedisplay();
}

void mouseMotion(int x, int y) {
    if(gameState != IN_GAME) return;
    int dx = x - CENTER_X;
    PLAYER_DIR += dx * TURN_SPEED * 0.1;
    generateRays();
    for (int i = 0; i < NUM_RAYS; i++) {
        castRay(&rays[i]);
    }
    glutPostRedisplay();
    glutWarpPointer(CENTER_X, CENTER_Y);
}


void handleMouseMotion(int x, int y) {
    
    if (gameState == MENU) {
        setCursor("textures/cursor.cur");
        menuMouseMotion(x, y);
    }
    else {
        mouseMotion(x, y);
    }
    if(gameState == STORY) {
        glutSetCursor(GLUT_CURSOR_NONE);
    }
    if(gameState == PAUSE) {
        glutSetCursor(GLUT_CURSOR_LEFT_ARROW);
        setCursor("textures/cursor.cur");
    }
}

void mouseClick(int button, int state, int x, int y) {
    if (gameState == MENU && button == GLUT_LEFT_BUTTON && state == GLUT_DOWN) {
        setCursor("textures/cursor.cur");
        if (hoverStart) {
            //glutSetCursor(GLUT_CURSOR_NONE);
            menuFadeOut = 1;
            menuFadeOutStartTime = glutGet(GLUT_ELAPSED_TIME);
            PlaySound("sounds/select.wav", NULL, SND_ASYNC | SND_FILENAME);
        } else if (hoverQuit) {
            exit(0);
        }
    }
}


void init(){
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(-SCREEN_WIDTH*5 + PLAYER_POS_X, SCREEN_WIDTH*5 + PLAYER_POS_X, -SCREEN_HEIGHT*5 + PLAYER_POS_Y, SCREEN_HEIGHT*5 + PLAYER_POS_Y);
    glMatrixMode(GL_MODELVIEW);
    glutWarpPointer(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
}




int main(int argc, char** argv){
    char path[MAX_PATH];
    GetModuleFileName(NULL, path, MAX_PATH);
    char* lastSlash = strrchr(path, '\\');
    if(lastSlash) *lastSlash = '\0';
    SetCurrentDirectory(path);
    _chdir(path);

    startButton = (Button){SCREEN_WIDTH / 2 - 100, SCREEN_HEIGHT / 2 + 100, 200, 50, "Start Game"};
    quitButton = (Button){SCREEN_WIDTH / 2 - 100, SCREEN_HEIGHT / 2 + 160, 200, 50, "Quit"};
    srand(time(0));
    generateMap();
    generateRays();
    double spawnDistance = 20000.0;
    enemy.x = PLAYER_POS_X + spawnDistance * cos(degToRad(PLAYER_DIR));
    enemy.y = PLAYER_POS_Y + spawnDistance * sin(degToRad(PLAYER_DIR));

    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(SCREEN_WIDTH, SCREEN_HEIGHT);
    glutCreateWindow("raycasting");
    init();
    glutFullScreen();
    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutIdleFunc(updateMovement);
    glutPassiveMotionFunc(handleMouseMotion);
    glutMouseFunc(mouseClick);
    loadMenuTextures();
    initMenuParticles();
    initRain();
    stbi_set_flip_vertically_on_load(1);
    loadTexture("textures/wall9.png");
    loadEnemyTexture("textures/enemy.png");
    stbi_set_flip_vertically_on_load(0);
    generateNoiseTextures();
    createFlashlightMaskTexture();
    loadPortalTextures();
    placePortals();
    playMultipleSounds();
    setCursor("textures/cursor.cur");

    glutMainLoop();
    return 0;
}