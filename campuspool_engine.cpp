/******************************************************************************
 * Project : CampusPool — A College-Only Ride Sharing System
 * Course  : Data Structures - I (DS-I)
 * File    : campuspool_engine.cpp
 *
 * Compile : g++ -std=c++17 campuspool_engine.cpp -o campuspool_engine
 * Run     : ./campuspool_engine               (Full DS-I Verification Report)
 *           ./campuspool_engine --interactive (Interactive CLI Login & Booking)
 *           ./campuspool_engine --json        (JSON Output for Web Server)
 ******************************************************************************/

#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <limits>

using namespace std;

// ============================================================================
// CORE ENTITIES
// ============================================================================
struct User {
    int prn;
    string name;
    string email;
    string password;
    string role;     // "Student" or "Faculty"
    string dept;     // "CS", "IT", "ENTC", "Mech"
    string year;     // "FY", "SY", "TY", "BTech", "Faculty"
    string div;      // "A", "B", "C"
    char gender;     // 'M' or 'F'
    double rating;
};

struct Ride {
    int id;
    int driverPrn;
    string originId;
    string destId;
    string timeStr;
    int departureMinutes;
    string vehicle;      // "Cab", "Auto", "Bike"
    int seatsLeft;
    int totalSeats;
    string restriction;  // "ALL", "FRIENDS_FOAF", "SAME_BRANCH", "GIRLS_ONLY", "FACULTY_ONLY"
    int urgency;         // 1 = Urgent (Train/Exam), 2 = Daily Class, 3 = Flexible
    double distanceKm;
    int splitFare;
};

struct JoinRequest {
    int reqId;
    int rideId;
    int passengerPrn;
    string requestedAt;
    string pickupNote;
};

struct HistoryEntry {
    int refId;
    int rideId;
    int passengerPrn;
    int driverPrn;
    string routeLabel;
    string timeStr;
    int fare;
    string vehicle;
};

int parseTimeToMinutes(const string& t) {
    if (t.size() < 5 || t[2] != ':') return 0;
    try {
        int h = stoi(t.substr(0, 2));
        int m = stoi(t.substr(3, 2));
        if (h < 0 || h > 23 || m < 0 || m > 59) return 0;
        return h * 60 + m;
    } catch (...) {
        return 0;
    }
}

// ============================================================================
// DS 1: HASH TABLE (Separate Chaining with Linked Nodes) — O(1) Avg Lookup
// Used for: User Registration/Login by PRN & Active Ride Lookup by ID
// ============================================================================
class UserHashTable {
private:
    struct HashNode {
        int keyPrn;
        User data;
        HashNode* next;
        HashNode(int k, const User& u) : keyPrn(k), data(u), next(nullptr) {}
    };
    static const int TABLE_SIZE = 11;
    HashNode* buckets[TABLE_SIZE];
    int totalUsers;

    int hashFunction(int key) const {
        return abs(key) % TABLE_SIZE;
    }

public:
    UserHashTable() : totalUsers(0) {
        for (int i = 0; i < TABLE_SIZE; ++i) buckets[i] = nullptr;
    }

    ~UserHashTable() {
        for (int i = 0; i < TABLE_SIZE; ++i) {
            HashNode* curr = buckets[i];
            while (curr) {
                HashNode* next = curr->next;
                delete curr;
                curr = next;
            }
            buckets[i] = nullptr;
        }
    }

    bool insertOrUpdate(const User& u) {
        int idx = hashFunction(u.prn);
        HashNode* curr = buckets[idx];
        while (curr) {
            if (curr->keyPrn == u.prn) {
                curr->data = u;
                return false;
            }
            curr = curr->next;
        }
        HashNode* newNode = new HashNode(u.prn, u);
        newNode->next = buckets[idx];
        buckets[idx] = newNode;
        totalUsers++;
        return true;
    }

    User* searchByPrn(int prn, int* comparisonsOut = nullptr) const {
        int idx = hashFunction(prn);
        HashNode* curr = buckets[idx];
        int comps = 0;
        while (curr) {
            comps++;
            if (curr->keyPrn == prn) {
                if (comparisonsOut) *comparisonsOut = comps;
                return &(curr->data);
            }
            curr = curr->next;
        }
        if (comparisonsOut) *comparisonsOut = comps;
        return nullptr;
    }

    User* authenticate(int prn, const string& password) const {
        User* u = searchByPrn(prn);
        if (u && u->password == password) return u;
        return nullptr;
    }

    vector<User> getAllUsers() const {
        vector<User> list;
        for (int i = 0; i < TABLE_SIZE; ++i) {
            HashNode* curr = buckets[i];
            while (curr) {
                list.push_back(curr->data);
                curr = curr->next;
            }
        }
        return list;
    }

    void printChains() const {
        cout << "\n[1] HASH TABLE (Separate Chaining) — User Directory (" << totalUsers << " Verified Members):\n";
        for (int i = 0; i < TABLE_SIZE; ++i) {
            cout << "  Bucket[" << setw(2) << i << "] -> ";
            HashNode* curr = buckets[i];
            if (!curr) cout << "NULL";
            while (curr) {
                cout << "[PRN:" << curr->data.prn << " | " << curr->data.name << " (" << curr->data.dept << ")] -> ";
                curr = curr->next;
            }
            if (buckets[i]) cout << "NULL";
            cout << "\n";
        }
    }
};

// ============================================================================
// DS 2: GRAPH ALGORITHMS (Dijkstra Shortest Route & BFS Mutual Connections)
// ============================================================================
class CampusRouteGraph {
private:
    struct Edge {
        int to;
        double weightKm;
    };
    vector<string> stopIds;
    vector<string> stopNames;
    vector<vector<Edge>> adj;

public:
    int addStop(const string& id, const string& name) {
        int idx = (int)stopIds.size();
        stopIds.push_back(id);
        stopNames.push_back(name);
        adj.push_back({});
        return idx;
    }

    int findStopIndex(const string& id) const {
        for (size_t i = 0; i < stopIds.size(); ++i) {
            if (stopIds[i] == id) return (int)i;
        }
        return -1;
    }

    string getStopName(const string& id) const {
        int idx = findStopIndex(id);
        return idx >= 0 ? stopNames[idx] : id;
    }

    void addCorridor(const string& uId, const string& vId, double km) {
        int u = findStopIndex(uId);
        int v = findStopIndex(vId);
        if (u >= 0 && v >= 0) {
            adj[u].push_back({v, km});
            adj[v].push_back({u, km});
        }
    }

    double dijkstraShortestPath(const string& startId, const string& endId, vector<string>* outPath = nullptr) const {
        int n = (int)stopIds.size();
        int src = findStopIndex(startId);
        int dst = findStopIndex(endId);
        if (src < 0 || dst < 0) return 0.0;

        vector<double> dist(n, 1e9);
        vector<int> parent(n, -1);
        vector<bool> visited(n, false);
        dist[src] = 0.0;

        for (int step = 0; step < n; ++step) {
            int u = -1;
            double best = 1e9;
            for (int i = 0; i < n; ++i) {
                if (!visited[i] && dist[i] < best) {
                    best = dist[i];
                    u = i;
                }
            }
            if (u == -1 || best >= 1e9) break;
            visited[u] = true;
            if (u == dst) break;

            for (const auto& edge : adj[u]) {
                if (!visited[edge.to] && dist[u] + edge.weightKm < dist[edge.to]) {
                    dist[edge.to] = dist[u] + edge.weightKm;
                    parent[edge.to] = u;
                }
            }
        }

        if (outPath) {
            outPath->clear();
            int curr = dst;
            while (curr != -1) {
                outPath->insert(outPath->begin(), stopNames[curr]);
                curr = parent[curr];
            }
        }
        return dist[dst];
    }
};

class FriendTrustGraph {
private:
    struct AdjNode {
        int prn;
        vector<int> friends;
    };
    vector<AdjNode> nodes;

    int findIndex(int prn) const {
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].prn == prn) return (int)i;
        }
        return -1;
    }

public:
    void ensureMember(int prn) {
        if (findIndex(prn) == -1) nodes.push_back({prn, {}});
    }

    void addFriendship(int prnA, int prnB) {
        if (prnA == prnB) return;
        ensureMember(prnA);
        ensureMember(prnB);
        int a = findIndex(prnA);
        int b = findIndex(prnB);
        bool existsAB = false;
        for (int f : nodes[a].friends) {
            if (f == prnB) { existsAB = true; break; }
        }
        if (!existsAB) nodes[a].friends.push_back(prnB);
        bool existsBA = false;
        for (int f : nodes[b].friends) {
            if (f == prnA) { existsBA = true; break; }
        }
        if (!existsBA) nodes[b].friends.push_back(prnA);
    }

    // Breadth-First Search (BFS) to find social connection degree (hops)
    int bfsConnectionDegree(int srcPrn, int targetPrn) const {
        if (srcPrn == targetPrn) return 0;
        int n = (int)nodes.size();
        vector<int> dist(n, -1);
        vector<int> q;
        int srcIdx = findIndex(srcPrn);
        if (srcIdx == -1) return 999;

        dist[srcIdx] = 0;
        q.push_back(srcIdx);
        size_t head = 0;

        while (head < q.size()) {
            int uIdx = q[head++];
            int d = dist[uIdx];
            for (int fPrn : nodes[uIdx].friends) {
                int vIdx = findIndex(fPrn);
                if (vIdx != -1 && dist[vIdx] == -1) {
                    dist[vIdx] = d + 1;
                    if (fPrn == targetPrn) return dist[vIdx];
                    q.push_back(vIdx);
                }
            }
        }
        return 999;
    }
};

// ============================================================================
// DS 3: MIN-HEAP / PRIORITY QUEUE — Ranking Rides by Urgency & Departure Time
// ============================================================================
class RideMinHeap {
private:
    vector<Ride> heap;

    int priorityScore(const Ride& r) const {
        return r.urgency * 10000 + r.departureMinutes;
    }

    void siftUp(int idx) {
        while (idx > 0) {
            int parent = (idx - 1) / 2;
            if (priorityScore(heap[idx]) < priorityScore(heap[parent])) {
                swap(heap[idx], heap[parent]);
                idx = parent;
            } else break;
        }
    }

    void siftDown(int idx) {
        int n = (int)heap.size();
        while (true) {
            int smallest = idx;
            int left = 2 * idx + 1;
            int right = 2 * idx + 2;
            if (left < n && priorityScore(heap[left]) < priorityScore(heap[smallest])) smallest = left;
            if (right < n && priorityScore(heap[right]) < priorityScore(heap[smallest])) smallest = right;
            if (smallest != idx) {
                swap(heap[idx], heap[smallest]);
                idx = smallest;
            } else break;
        }
    }

public:
    void insert(const Ride& r) {
        heap.push_back(r);
        siftUp((int)heap.size() - 1);
    }

    bool isEmpty() const { return heap.empty(); }

    Ride extractMin() {
        Ride top = heap.front();
        heap[0] = heap.back();
        heap.pop_back();
        if (!heap.empty()) siftDown(0);
        return top;
    }
};

// ============================================================================
// DS 4: QUEUE (FIFO) & STACK (LIFO) — Join Request Queue & Undo Stack
// ============================================================================
class JoinRequestQueue {
private:
    struct QNode {
        JoinRequest data;
        QNode* next;
        QNode(const JoinRequest& r) : data(r), next(nullptr) {}
    };
    QNode* frontNode;
    QNode* rearNode;
    int count;

public:
    JoinRequestQueue() : frontNode(nullptr), rearNode(nullptr), count(0) {}

    ~JoinRequestQueue() {
        while (frontNode) {
            QNode* temp = frontNode;
            frontNode = frontNode->next;
            delete temp;
        }
        rearNode = nullptr;
    }

    void enqueue(const JoinRequest& req) {
        QNode* node = new QNode(req);
        if (!rearNode) {
            frontNode = rearNode = node;
        } else {
            rearNode->next = node;
            rearNode = node;
        }
        count++;
    }

    bool dequeue(JoinRequest& outReq) {
        if (!frontNode) return false;
        QNode* temp = frontNode;
        outReq = temp->data;
        frontNode = frontNode->next;
        if (!frontNode) rearNode = nullptr;
        delete temp;
        count--;
        return true;
    }

    int size() const { return count; }
};

class UndoStack {
private:
    struct StackNode {
        string actionDescription;
        StackNode* next;
        StackNode(const string& desc) : actionDescription(desc), next(nullptr) {}
    };
    StackNode* topNode;
    int count;

public:
    UndoStack() : topNode(nullptr), count(0) {}

    ~UndoStack() {
        while (topNode) {
            StackNode* temp = topNode;
            topNode = topNode->next;
            delete temp;
        }
    }

    void push(const string& desc) {
        StackNode* node = new StackNode(desc);
        node->next = topNode;
        topNode = node;
        count++;
    }

    bool pop(string& outDesc) {
        if (!topNode) return false;
        StackNode* temp = topNode;
        outDesc = temp->actionDescription;
        topNode = topNode->next;
        delete temp;
        count--;
        return true;
    }

    int size() const { return count; }
};

// ============================================================================
// DS 5: BINARY SEARCH TREE (BST) & ACADEMIC HIERARCHY TREE
// ============================================================================
class RideTimeBST {
private:
    struct BSTNode {
        int departureMinutes;
        vector<Ride> rides;
        BSTNode* left;
        BSTNode* right;
        BSTNode(int mins, const Ride& r) : departureMinutes(mins), left(nullptr), right(nullptr) {
            rides.push_back(r);
        }
    };
    BSTNode* root;

    BSTNode* insertRec(BSTNode* node, int mins, const Ride& r) {
        if (!node) return new BSTNode(mins, r);
        if (mins == node->departureMinutes) node->rides.push_back(r);
        else if (mins < node->departureMinutes) node->left = insertRec(node->left, mins, r);
        else node->right = insertRec(node->right, mins, r);
        return node;
    }

    void rangeQueryRec(BSTNode* node, int lowMins, int highMins, vector<Ride>& out) const {
        if (!node) return;
        if (lowMins < node->departureMinutes) rangeQueryRec(node->left, lowMins, highMins, out);
        if (lowMins <= node->departureMinutes && node->departureMinutes <= highMins) {
            for (const auto& r : node->rides) out.push_back(r);
        }
        if (node->departureMinutes < highMins) rangeQueryRec(node->right, lowMins, highMins, out);
    }

    void freeRec(BSTNode* node) {
        if (!node) return;
        freeRec(node->left);
        freeRec(node->right);
        delete node;
    }

public:
    RideTimeBST() : root(nullptr) {}

    ~RideTimeBST() {
        freeRec(root);
        root = nullptr;
    }

    void insert(const Ride& r) {
        root = insertRec(root, r.departureMinutes, r);
    }

    vector<Ride> searchByTimeWindow(const string& startStr, const string& endStr) const {
        vector<Ride> results;
        rangeQueryRec(root, parseTimeToMinutes(startStr), parseTimeToMinutes(endStr), results);
        return results;
    }
};

class CollegeHierarchyTree {
private:
    struct TreeNode {
        string label;
        vector<TreeNode*> children;
        vector<int> memberPrns;
        TreeNode(const string& l) : label(l) {}
    };
    TreeNode* root;

    TreeNode* getOrCreateChild(TreeNode* parent, const string& label) {
        for (auto* c : parent->children) {
            if (c->label == label) return c;
        }
        TreeNode* created = new TreeNode(label);
        parent->children.push_back(created);
        return created;
    }

    void freeTree(TreeNode* node) {
        if (!node) return;
        for (auto* c : node->children) freeTree(c);
        delete node;
    }

public:
    CollegeHierarchyTree() {
        root = new TreeNode("VIT Pune");
    }

    ~CollegeHierarchyTree() {
        freeTree(root);
        root = nullptr;
    }

    void insertMember(const User& u) {
        TreeNode* deptNode = getOrCreateChild(root, u.dept);
        TreeNode* yearNode = getOrCreateChild(deptNode, u.year);
        TreeNode* divNode = getOrCreateChild(yearNode, "Div-" + u.div);
        divNode->memberPrns.push_back(u.prn);
    }

    void printHierarchy() const {
        cout << "\n[5B] N-ARY COLLEGE HIERARCHY TREE (Campus -> Department -> Year -> Division):\n";
        cout << "  " << root->label << "\n";
        for (auto* d : root->children) {
            cout << "   |-- Dept: " << d->label << "\n";
            for (auto* y : d->children) {
                cout << "        |-- Year: " << y->label << " -> ";
                for (auto* dv : y->children) {
                    cout << dv->label << "(" << dv->memberPrns.size() << " members) ";
                }
                cout << "\n";
            }
        }
    }
};

// ============================================================================
// DS 6: SINGLY LINKED LIST — Chronological Ride History Log
// ============================================================================
class RideHistoryLinkedList {
private:
    struct ListNode {
        HistoryEntry data;
        ListNode* next;
        ListNode(const HistoryEntry& e) : data(e), next(nullptr) {}
    };
    ListNode* head;
    ListNode* tail;
    int length;

public:
    RideHistoryLinkedList() : head(nullptr), tail(nullptr), length(0) {}

    ~RideHistoryLinkedList() {
        while (head) {
            ListNode* temp = head;
            head = head->next;
            delete temp;
        }
        tail = nullptr;
    }

    void append(const HistoryEntry& entry) {
        ListNode* node = new ListNode(entry);
        if (!head) {
            head = tail = node;
        } else {
            tail->next = node;
            tail = node;
        }
        length++;
    }

    void printHistory() const {
        cout << "\n[6] SINGLY LINKED LIST — Completed & Confirmed Trips (" << length << " nodes):\n  HEAD -> ";
        ListNode* curr = head;
        while (curr) {
            cout << "[Ride#" << curr->data.rideId << " | " << curr->data.routeLabel
                 << " | Rs." << curr->data.fare << "] -> ";
            curr = curr->next;
        }
        cout << "NULL\n";
    }
};

// ============================================================================
// DS 7: SORTING ENGINE — MergeSort (By Time) & QuickSort (By Fare / Seats)
// ============================================================================
namespace SortingEngine {
    void mergeByTime(vector<Ride>& arr, int left, int mid, int right) {
        vector<Ride> temp;
        int i = left, j = mid + 1;
        while (i <= mid && j <= right) {
            if (arr[i].departureMinutes <= arr[j].departureMinutes) temp.push_back(arr[i++]);
            else temp.push_back(arr[j++]);
        }
        while (i <= mid) temp.push_back(arr[i++]);
        while (j <= right) temp.push_back(arr[j++]);
        for (size_t k = 0; k < temp.size(); ++k) arr[left + k] = temp[k];
    }

    void mergeSortByTime(vector<Ride>& arr, int left, int right) {
        if (left >= right) return;
        int mid = left + (right - left) / 2;
        mergeSortByTime(arr, left, mid);
        mergeSortByTime(arr, mid + 1, right);
        mergeByTime(arr, left, mid, right);
    }

    int partitionByFare(vector<Ride>& arr, int low, int high) {
        int pivotFare = arr[high].splitFare;
        int i = low - 1;
        for (int j = low; j < high; ++j) {
            if (arr[j].splitFare <= pivotFare) {
                i++;
                swap(arr[i], arr[j]);
            }
        }
        swap(arr[i + 1], arr[high]);
        return i + 1;
    }

    void quickSortByFare(vector<Ride>& arr, int low, int high) {
        if (low < high) {
            int p = partitionByFare(arr, low, high);
            quickSortByFare(arr, low, p - 1);
            quickSortByFare(arr, p + 1, high);
        }
    }
}

// ============================================================================
// MAIN ENGINE INITIALIZATION & EXECUTION MODES
// ============================================================================
int main(int argc, char* argv[]) {
    UserHashTable userTable;
    CampusRouteGraph routeGraph;
    FriendTrustGraph trustGraph;
    RideMinHeap minHeap;
    JoinRequestQueue requestQueue;
    UndoStack undoStack;
    RideTimeBST timeBST;
    CollegeHierarchyTree hierarchyTree;
    RideHistoryLinkedList historyList;

    // 1. Seed Campus & City Stops
    routeGraph.addStop("VIT_GATE", "VIT Main Gate");
    routeGraph.addStop("HOSTEL", "Hostel Block");
    routeGraph.addStop("BIBWEWADI", "Bibwewadi");
    routeGraph.addStop("KATRAJ", "Katraj Chowk");
    routeGraph.addStop("SWARGATE", "Swargate Metro");
    routeGraph.addStop("KOTHRUD", "Kothrud Depot");
    routeGraph.addStop("PUNE_JN", "Pune Junction");
    routeGraph.addStop("VIMAN", "Viman Nagar");

    routeGraph.addCorridor("VIT_GATE", "HOSTEL", 1.2);
    routeGraph.addCorridor("VIT_GATE", "BIBWEWADI", 1.5);
    routeGraph.addCorridor("VIT_GATE", "KATRAJ", 3.4);
    routeGraph.addCorridor("HOSTEL", "BIBWEWADI", 2.0);
    routeGraph.addCorridor("BIBWEWADI", "SWARGATE", 3.2);
    routeGraph.addCorridor("KATRAJ", "SWARGATE", 5.8);
    routeGraph.addCorridor("SWARGATE", "KOTHRUD", 6.1);
    routeGraph.addCorridor("SWARGATE", "PUNE_JN", 4.3);
    routeGraph.addCorridor("KOTHRUD", "PUNE_JN", 7.4);
    routeGraph.addCorridor("PUNE_JN", "VIMAN", 7.8);

    // 2. Seed Initial Verified Members
    vector<User> initialUsers = {
        {124101, "Aarav Kulkarni", "aarav.kulkarni@vit.edu", "pass", "Student", "CS", "SY", "A", 'M', 4.9},
        {124102, "Riya Deshmukh", "riya.deshmukh@vit.edu", "pass", "Student", "CS", "SY", "A", 'F', 4.95},
        {124103, "Kabir Joshi", "kabir.joshi@vit.edu", "pass", "Student", "IT", "SY", "B", 'M', 4.8},
        {124104, "Ananya Nair", "ananya.nair@vit.edu", "pass", "Student", "ENTC", "TY", "A", 'F', 4.85},
        {124105, "Rohan Patil", "rohan.patil@vit.edu", "pass", "Student", "CS", "SY", "B", 'M', 4.75},
        {900201, "Prof. S. Gokhale", "s.gokhale@vit.edu", "pass", "Faculty", "CS", "Faculty", "A", 'M', 5.0}
    };

    for (const auto& u : initialUsers) {
        userTable.insertOrUpdate(u);
        hierarchyTree.insertMember(u);
        trustGraph.ensureMember(u.prn);
    }

    trustGraph.addFriendship(124101, 124102);
    trustGraph.addFriendship(124101, 124103);
    trustGraph.addFriendship(124102, 124104);
    trustGraph.addFriendship(124101, 124105);

    // 3. Seed Active Rides
    auto createRide = [&](int id, int driverPrn, string orig, string dest, string tStr, string veh, int seats, string rest, int urg) {
        double km = routeGraph.dijkstraShortestPath(orig, dest);
        int base = (veh == "Bike") ? 15 : 35;
        int perKm = (veh == "Bike") ? 7 : 14;
        int splitFare = max(20, (int)round((base + km * perKm) / max(2, seats)));
        Ride r = {id, driverPrn, orig, dest, tStr, parseTimeToMinutes(tStr), veh, seats, seats, rest, urg, km, splitFare};
        minHeap.insert(r);
        timeBST.insert(r);
        return r;
    };

    vector<Ride> allRides = {
        createRide(501, 124101, "VIT_GATE", "PUNE_JN", "17:30", "Cab", 3, "ALL", 1),
        createRide(502, 124102, "HOSTEL", "KOTHRUD", "18:00", "Cab", 2, "GIRLS_ONLY", 2),
        createRide(503, 124103, "VIT_GATE", "SWARGATE", "08:15", "Bike", 1, "FRIENDS_FOAF", 1),
        createRide(504, 124105, "KATRAJ", "VIT_GATE", "08:00", "Auto", 2, "SAME_BRANCH", 2),
        createRide(505, 900201, "VIT_GATE", "VIMAN", "17:00", "Cab", 3, "FACULTY_ONLY", 3)
    };

    requestQueue.enqueue({901, 501, 124103, "16:50", "Near VIT Main Gate"});
    historyList.append({301, 490, 124102, 124101, "VIT Main Gate -> Swargate Metro", "Yesterday 18:10", 32, "Cab"});

    // JSON OUTPUT MODE FOR BACKEND BRIDGE
    if (argc > 1 && string(argv[1]) == "--json") {
        vector<string> samplePath;
        double sampleDist = routeGraph.dijkstraShortestPath("VIT_GATE", "PUNE_JN", &samplePath);
        int sampleHops = trustGraph.bfsConnectionDegree(124101, 124104);
        cout << "{"
             << "\"status\":\"ok\","
             << "\"engine\":\"C++17 DS-I Engine\","
             << "\"verifiedUsers\":" << initialUsers.size() << ","
             << "\"activeRides\":" << allRides.size() << ","
             << "\"dijkstraSampleKm\":" << fixed << setprecision(1) << sampleDist << ","
             << "\"bfsHopsSample\":" << sampleHops << ","
             << "\"dataStructures\":["
             << "\"Separate Chaining Hash Table (O(1) avg)\","
             << "\"Weighted Graph + Dijkstra Shortest Path\","
             << "\"Social Trust Graph + BFS Hops\","
             << "\"Min-Heap Priority Queue\","
             << "\"FIFO Linked Queue & LIFO Undo Stack\","
             << "\"Departure Time BST (Range Query) & N-ary Hierarchy Tree\","
             << "\"Singly Linked List & MergeSort / QuickSort\""
             << "]"
             << "}\n";
        return 0;
    }

    // INTERACTIVE CLI LOGIN & REGISTRATION MODE
    if (argc > 1 && string(argv[1]) == "--interactive") {
        cout << "=========================================================\n";
        cout << " CampusPool C++ Interactive Authentication & DS-I Console\n";
        cout << "=========================================================\n";
        cout << "1. Register New Campus ID (Insert into Hash Table & Tree)\n";
        cout << "2. Login with Existing PRN\nChoice: ";
        int ch = 0;
        if (cin >> ch && ch == 1) {
            User nu;
            cout << "Enter Numeric PRN (e.g. 124108): "; cin >> nu.prn;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Enter Full Name: "; getline(cin, nu.name);
            cout << "Enter College Email: "; cin >> nu.email;
            cout << "Create Password: "; cin >> nu.password;
            cout << "Department (CS/IT/ENTC/Mech): "; cin >> nu.dept;
            cout << "Year (FY/SY/TY/BTech): "; cin >> nu.year;
            nu.role = "Student"; nu.div = "A"; nu.gender = 'M'; nu.rating = 5.0;
            userTable.insertOrUpdate(nu);
            hierarchyTree.insertMember(nu);
            trustGraph.ensureMember(nu.prn);
            cout << "\n[SUCCESS] Registered " << nu.name << " (PRN " << nu.prn
                 << ") in Hash Table Bucket #" << (abs(nu.prn) % 11) << "!\n";
        } else if (ch == 2) {
            int prn = 0;
            string pwd;
            cout << "Enter Numeric PRN (e.g. 124101): "; cin >> prn;
            cout << "Enter Password (default 'pass'): "; cin >> pwd;
            User* logged = userTable.authenticate(prn, pwd);
            if (logged) {
                cout << "\n[WELCOME] Authenticated " << logged->name << " (" << logged->dept << " - " << logged->year << ")\n";
            } else {
                cout << "\n[AUTH FAILED] Invalid PRN or password. Continuing to DS-I report...\n";
            }
        }

        int menuOp = 0;
        while (true) {
            cout << "\n--- Interactive DS-I Menu ---\n"
                 << "1. Shortest Route (Dijkstra)\n"
                 << "2. Search Rides by Time Window (BST)\n"
                 << "3. Check Friend Hops (BFS)\n"
                 << "4. Show Full DS-I Report & Exit\n"
                 << "Select: ";
            if (!(cin >> menuOp) || menuOp == 4) break;
            if (menuOp == 1) {
                string o, d;
                cout << "Stops: VIT_GATE, HOSTEL, BIBWEWADI, KATRAJ, SWARGATE, KOTHRUD, PUNE_JN, VIMAN\n";
                cout << "Origin ID: "; cin >> o;
                cout << "Dest ID: "; cin >> d;
                vector<string> rPath;
                double km = routeGraph.dijkstraShortestPath(o, d, &rPath);
                if (rPath.empty() || km >= 1e8) cout << "  No valid route found.\n";
                else {
                    cout << "  Shortest Path (" << fixed << setprecision(1) << km << " km): ";
                    for (size_t i = 0; i < rPath.size(); ++i) cout << rPath[i] << (i + 1 < rPath.size() ? " -> " : "\n");
                }
            } else if (menuOp == 2) {
                string sT, eT;
                cout << "Start time (HH:MM): "; cin >> sT;
                cout << "End time (HH:MM): "; cin >> eT;
                vector<Ride> found = timeBST.searchByTimeWindow(sT, eT);
                cout << "  Found " << found.size() << " ride(s):\n";
                for (const auto& r : found) {
                    cout << "  - " << r.timeStr << " | Ride #" << r.id << ": " << routeGraph.getStopName(r.originId)
                         << " -> " << routeGraph.getStopName(r.destId) << " (Rs." << r.splitFare << ")\n";
                }
            } else if (menuOp == 3) {
                int p1, p2;
                cout << "PRN 1: "; cin >> p1;
                cout << "PRN 2: "; cin >> p2;
                int h = trustGraph.bfsConnectionDegree(p1, p2);
                if (h >= 999) cout << "  No connection path.\n";
                else cout << "  Connection degree: " << h << " hop(s)\n";
            }
        }
    }

    // DEFAULT REPORT: PRINT ALL 7 DATA STRUCTURES IN ACTION FOR VIVA
    cout << "====================================================================\n";
    cout << "   CAMPUSPOOL C++17 DATA STRUCTURES (DS-I) VERIFICATION ENGINE\n";
    cout << "====================================================================\n";

    // 1. Hash Table
    userTable.printChains();

    // 2. Dijkstra + BFS
    vector<string> path;
    double distKm = routeGraph.dijkstraShortestPath("VIT_GATE", "PUNE_JN", &path);
    cout << "\n[2A] GRAPH (Dijkstra Shortest Path: VIT Main Gate -> Pune Junction):\n  Route: ";
    for (size_t i = 0; i < path.size(); ++i) {
        cout << path[i] << (i + 1 < path.size() ? " -> " : "");
    }
    cout << " (" << fixed << setprecision(1) << distKm << " km)\n";

    cout << "[2B] GRAPH (BFS Mutual Friend Hop Distance from PRN 124101):\n";
    cout << "  -> To Riya (124102): " << trustGraph.bfsConnectionDegree(124101, 124102) << " hop (Direct Friend)\n";
    cout << "  -> To Ananya (124104): " << trustGraph.bfsConnectionDegree(124101, 124104) << " hops (Friend-of-Friend)\n";

    // 3. Min-Heap
    cout << "\n[3] MIN-HEAP PRIORITY QUEUE (Extracted by Urgency + Departure Time):\n";
    RideMinHeap heapCopy = minHeap;
    while (!heapCopy.isEmpty()) {
        Ride top = heapCopy.extractMin();
        cout << "  [Urgency " << top.urgency << " | " << top.timeStr << "] Ride #" << top.id
             << ": " << routeGraph.getStopName(top.originId) << " -> " << routeGraph.getStopName(top.destId)
             << " (Rs." << top.splitFare << "/seat)\n";
    }

    // 4. FIFO Queue & LIFO Undo Stack
    JoinRequest approvedReq;
    if (requestQueue.dequeue(approvedReq)) {
        cout << "\n[4] FIFO QUEUE & LIFO UNDO STACK:\n";
        cout << "  Dequeued Request #" << approvedReq.reqId << " (Passenger PRN " << approvedReq.passengerPrn << ")\n";
        historyList.append({302, approvedReq.rideId, approvedReq.passengerPrn, 124101, "VIT Main Gate -> Pune Junction", "17:30", 50, "Cab"});
        undoStack.push("Approved Request #901 on Ride #501");
        cout << "  Pushed frame to LIFO Undo Stack (Current Stack Depth = " << undoStack.size() << ")\n";
    }

    // 5. BST Range Search & N-ary Hierarchy Tree
    cout << "\n[5A] BINARY SEARCH TREE (BST Range Search: 07:30 to 17:45):\n";
    vector<Ride> windowRides = timeBST.searchByTimeWindow("07:30", "17:45");
    for (const auto& r : windowRides) {
        cout << "  -> " << r.timeStr << " | Ride #" << r.id << " (" << routeGraph.getStopName(r.originId)
             << " -> " << routeGraph.getStopName(r.destId) << ")\n";
    }
    hierarchyTree.printHierarchy();

    // 6. Singly Linked List
    historyList.printHistory();

    // 7. Sorting (MergeSort & QuickSort)
    vector<Ride> sortedByFare = allRides;
    SortingEngine::quickSortByFare(sortedByFare, 0, (int)sortedByFare.size() - 1);
    cout << "\n[7] SORTING (QuickSort by Split Fare Ascending):\n  ";
    for (const auto& r : sortedByFare) {
        cout << "[Ride#" << r.id << ": Rs." << r.splitFare << "] ";
    }
    cout << "\n====================================================================\n";

    cout << "\nPress ENTER to close the engine...";
    cin.ignore();
    cin.get();
    return 0;
}