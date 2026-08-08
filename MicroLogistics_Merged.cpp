/*
================================================================================
 MicroLogistics — Smart City Delivery Engine
 PHASE 5: main.cpp — Tying Everything Together Into a Terminal Simulation
================================================================================

 Cumulative file: carries forward every data structure from Phases 1-4
 unchanged (ProductTrie, InventoryBST, OrderMaxHeap, CityGraph + Dijkstra,
 TruckPacker, DeliveryLogSorter), then adds ONE small additive method to
 CityGraph (getAllNodeIds(), clearly marked below — no existing behavior is
 touched) plus the new MicroLogisticsSystem class and main() that drive the
 interactive simulation.

 THE SIMULATION
 --------------
 A single MicroLogisticsSystem instance owns every Phase 1-4 structure and
 exposes a menu-driven terminal UI:

   1. Search Products            -> ProductTrie::autocomplete()
   2. Inventory Price Range Query -> InventoryBST::rangeQuery()
   3. Place a New Order          -> OrderMaxHeap::push()
   4. Dispatch Next Truck        -> drains OrderMaxHeap, runs
                                     TruckPacker (0/1 Knapsack) to decide
                                     which waiting orders fit, then
                                     CityGraph::findShortestRoute() (Dijkstra)
                                     to route each one from the depot,
                                     producing DeliveryLog entries
   5. View Delivery Logs         -> DeliveryLogSorter::sortByTimestamp()
   6. View City Map
   7. View Pending Queue Size
   0. Exit

 Compile:  g++ -std=c++17 -Wall -O2 Phase5_main.cpp -o micrologistics
 Run:      ./micrologistics
================================================================================
*/

#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <cctype>
#include <algorithm>
#include <stdexcept>
#include <limits>
#include <cmath>
#include <iomanip>

// ============================================================================
// PHASE 1 (CARRIED FORWARD, UNCHANGED) — CORE DATA STRUCTURES
// ============================================================================

struct Product {
    std::string product_id;
    std::string name;
    double price;
    double weight;
};

struct Order {
    std::string order_id;
    std::string product_id;
    std::string destination_node_id;
    int priority_score; // Higher = VIP
    double weight;
};

// Represents an intersection in the city grid
struct GraphNode {
    std::string node_id;
    std::string name;
    // Edges are managed by CityGraph (Phase 3), not stored on the node itself
};

// ============================================================================
// PHASE 1 (CARRIED FORWARD, UNCHANGED) — TRIE FOR PRODUCT AUTOCOMPLETE
// ============================================================================

class TrieNode {
public:
    std::unordered_map<char, std::unique_ptr<TrieNode>> children;
    bool is_end_of_word;
    std::string product_id;

    TrieNode() : is_end_of_word(false), product_id("") {}
};

class ProductTrie {
private:
    std::unique_ptr<TrieNode> root;

    void findWordsWithPrefix(const TrieNode* node, std::string current_prefix, std::vector<std::string>& results) const {
        if (!node) return;
        if (node->is_end_of_word) {
            results.push_back(current_prefix + " [ID: " + node->product_id + "]");
        }
        for (const auto& pair : node->children) {
            findWordsWithPrefix(pair.second.get(), current_prefix + pair.first, results);
        }
    }

public:
    ProductTrie() {
        root = std::make_unique<TrieNode>();
    }

    void insert(const std::string& word, const std::string& prod_id) {
        TrieNode* current = root.get();
        for (char ch : word) {
            char lower_ch = std::tolower(ch);
            if (current->children.find(lower_ch) == current->children.end()) {
                current->children[lower_ch] = std::make_unique<TrieNode>();
            }
            current = current->children[lower_ch].get();
        }
        current->is_end_of_word = true;
        current->product_id = prod_id;
    }

    std::vector<std::string> autocomplete(const std::string& prefix) const {
        std::vector<std::string> results;
        const TrieNode* current = root.get();
        std::string search_prefix = "";
        for (char ch : prefix) {
            char lower_ch = std::tolower(ch);
            if (current->children.find(lower_ch) == current->children.end()) {
                return results;
            }
            current = current->children.at(lower_ch).get();
            search_prefix += lower_ch;
        }
        findWordsWithPrefix(current, search_prefix, results);
        return results;
    }
};

// ============================================================================
// PHASE 2 (CARRIED FORWARD, UNCHANGED) — INVENTORY BST
// ============================================================================

struct InventoryNode {
    std::vector<Product> products;
    std::unique_ptr<InventoryNode> left;
    std::unique_ptr<InventoryNode> right;

    explicit InventoryNode(const Product& p) {
        products.push_back(p);
    }

    double key() const { return products.front().price; }
};

class InventoryBST {
private:
    std::unique_ptr<InventoryNode> root;
    size_t node_count;

    void insertHelper(std::unique_ptr<InventoryNode>& node, const Product& product) {
        if (!node) {
            node = std::make_unique<InventoryNode>(product);
            ++node_count;
            return;
        }
        if (product.price < node->key()) {
            insertHelper(node->left, product);
        } else if (product.price > node->key()) {
            insertHelper(node->right, product);
        } else {
            node->products.push_back(product);
        }
    }

    void rangeQueryHelper(const InventoryNode* node, double minPrice, double maxPrice,
                          std::vector<Product>& results) const {
        if (!node) return;
        if (node->key() > minPrice) {
            rangeQueryHelper(node->left.get(), minPrice, maxPrice, results);
        }
        if (node->key() >= minPrice && node->key() <= maxPrice) {
            for (const auto& p : node->products) results.push_back(p);
        }
        if (node->key() < maxPrice) {
            rangeQueryHelper(node->right.get(), minPrice, maxPrice, results);
        }
    }

    const InventoryNode* findMinNode(const InventoryNode* node) const {
        while (node->left) node = node->left.get();
        return node;
    }

    void eraseNode(std::unique_ptr<InventoryNode>& node) {
        if (!node->left && !node->right) {
            node.reset();
        } else if (!node->left) {
            node = std::move(node->right);
        } else if (!node->right) {
            node = std::move(node->left);
        } else {
            const InventoryNode* successor = findMinNode(node->right.get());
            double successorPrice = successor->key();
            node->products = successor->products;
            removeAllAtPrice(node->right, successorPrice);
            return;
        }
        --node_count;
    }

    void removeAllAtPrice(std::unique_ptr<InventoryNode>& node, double price) {
        if (!node) return;
        if (price < node->key()) {
            removeAllAtPrice(node->left, price);
        } else if (price > node->key()) {
            removeAllAtPrice(node->right, price);
        } else {
            node->products.clear();
            eraseNode(node);
        }
    }

    bool removeHelper(std::unique_ptr<InventoryNode>& node, double price, const std::string& product_id) {
        if (!node) return false;
        if (price < node->key()) return removeHelper(node->left, price, product_id);
        if (price > node->key()) return removeHelper(node->right, price, product_id);

        auto& bucket = node->products;
        auto it = std::find_if(bucket.begin(), bucket.end(),
                                [&](const Product& p) { return p.product_id == product_id; });
        if (it == bucket.end()) return false;

        bucket.erase(it);
        if (bucket.empty()) {
            eraseNode(node);
        }
        return true;
    }

    void inorderHelper(const InventoryNode* node, std::vector<Product>& results) const {
        if (!node) return;
        inorderHelper(node->left.get(), results);
        for (const auto& p : node->products) results.push_back(p);
        inorderHelper(node->right.get(), results);
    }

public:
    InventoryBST() : root(nullptr), node_count(0) {}

    void insert(const Product& product) {
        insertHelper(root, product);
    }

    std::vector<Product> rangeQuery(double minPrice, double maxPrice) const {
        if (minPrice > maxPrice) std::swap(minPrice, maxPrice);
        std::vector<Product> results;
        rangeQueryHelper(root.get(), minPrice, maxPrice, results);
        return results;
    }

    bool remove(double price, const std::string& product_id) {
        return removeHelper(root, price, product_id);
    }

    std::vector<Product> getSortedInventory() const {
        std::vector<Product> results;
        inorderHelper(root.get(), results);
        return results;
    }

    size_t distinctPriceCount() const { return node_count; }
    bool empty() const { return root == nullptr; }
};

// ============================================================================
// PHASE 2 (CARRIED FORWARD, UNCHANGED) — ORDER MAX-HEAP
// ============================================================================

class OrderMaxHeap {
private:
    std::vector<Order> heap;

    static size_t parent(size_t i)     { return (i - 1) / 2; }
    static size_t leftChild(size_t i)  { return 2 * i + 1; }
    static size_t rightChild(size_t i) { return 2 * i + 2; }

    void siftUp(size_t i) {
        while (i > 0 && heap[parent(i)].priority_score < heap[i].priority_score) {
            std::swap(heap[parent(i)], heap[i]);
            i = parent(i);
        }
    }

    void siftDown(size_t i) {
        size_t n = heap.size();
        while (true) {
            size_t largest = i;
            size_t l = leftChild(i);
            size_t r = rightChild(i);
            if (l < n && heap[l].priority_score > heap[largest].priority_score) largest = l;
            if (r < n && heap[r].priority_score > heap[largest].priority_score) largest = r;
            if (largest == i) break;
            std::swap(heap[i], heap[largest]);
            i = largest;
        }
    }

public:
    bool isEmpty() const { return heap.empty(); }
    size_t size() const { return heap.size(); }

    void push(const Order& order) {
        heap.push_back(order);
        siftUp(heap.size() - 1);
    }

    const Order& peek() const {
        if (heap.empty()) throw std::underflow_error("OrderMaxHeap::peek() called on an empty heap");
        return heap.front();
    }

    Order extractMax() {
        if (heap.empty()) throw std::underflow_error("OrderMaxHeap::extractMax() called on an empty heap");
        Order maxOrder = heap.front();
        heap.front() = heap.back();
        heap.pop_back();
        if (!heap.empty()) siftDown(0);
        return maxOrder;
    }
};

// ============================================================================
// PHASE 3 (CARRIED FORWARD, UNCHANGED) — DIJKSTRA'S MIN-HEAP
// ============================================================================

struct DistanceEntry {
    std::string node_id;
    double distance;
};

class DistanceMinHeap {
private:
    std::vector<DistanceEntry> heap;

    static size_t parent(size_t i)     { return (i - 1) / 2; }
    static size_t leftChild(size_t i)  { return 2 * i + 1; }
    static size_t rightChild(size_t i) { return 2 * i + 2; }

    void siftUp(size_t i) {
        while (i > 0 && heap[parent(i)].distance > heap[i].distance) {
            std::swap(heap[parent(i)], heap[i]);
            i = parent(i);
        }
    }

    void siftDown(size_t i) {
        size_t n = heap.size();
        while (true) {
            size_t smallest = i;
            size_t l = leftChild(i);
            size_t r = rightChild(i);
            if (l < n && heap[l].distance < heap[smallest].distance) smallest = l;
            if (r < n && heap[r].distance < heap[smallest].distance) smallest = r;
            if (smallest == i) break;
            std::swap(heap[i], heap[smallest]);
            i = smallest;
        }
    }

public:
    bool isEmpty() const { return heap.empty(); }

    void push(const std::string& node_id, double distance) {
        heap.push_back({node_id, distance});
        siftUp(heap.size() - 1);
    }

    DistanceEntry extractMin() {
        if (heap.empty()) throw std::underflow_error("DistanceMinHeap::extractMin() called on an empty heap");
        DistanceEntry minEntry = heap.front();
        heap.front() = heap.back();
        heap.pop_back();
        if (!heap.empty()) siftDown(0);
        return minEntry;
    }
};

// ============================================================================
// PHASE 3 (CARRIED FORWARD) — CITYGRAPH + DIJKSTRA
// ----------------------------------------------------------------------------
// ONE ADDITIVE METHOD FOR PHASE 5: getAllNodeIds(). Nothing else in this
// class changed from Phase 3 — a "View City Map" menu screen just needs a
// way to enumerate every intersection, which nothing so far required.
// ============================================================================

class CityGraph {
private:
    std::unordered_map<std::string, std::unique_ptr<GraphNode>> nodes;
    std::unordered_map<std::string, std::vector<std::pair<std::string, double>>> adjacency_list;

public:
    void addIntersection(const std::string& node_id, const std::string& name) {
        if (nodes.find(node_id) != nodes.end()) return;
        auto node = std::make_unique<GraphNode>();
        node->node_id = node_id;
        node->name = name;
        nodes[node_id] = std::move(node);
        adjacency_list[node_id];
    }

    bool hasIntersection(const std::string& node_id) const {
        return nodes.find(node_id) != nodes.end();
    }

    std::string getName(const std::string& node_id) const {
        auto it = nodes.find(node_id);
        return it != nodes.end() ? it->second->name : "";
    }

    size_t intersectionCount() const { return nodes.size(); }

    // NEW IN PHASE 5: lists every intersection id currently in the graph,
    // so the terminal UI can render a full city-map listing on demand.
    std::vector<std::string> getAllNodeIds() const {
        std::vector<std::string> ids;
        ids.reserve(nodes.size());
        for (const auto& entry : nodes) ids.push_back(entry.first);
        return ids;
    }

    void addRoad(const std::string& from, const std::string& to, double weight) {
        if (weight < 0.0) {
            throw std::invalid_argument("CityGraph::addRoad: Dijkstra requires non-negative edge weights");
        }
        if (!hasIntersection(from) || !hasIntersection(to)) {
            throw std::invalid_argument("CityGraph::addRoad: both intersections must be added via addIntersection() first");
        }
        adjacency_list[from].emplace_back(to, weight);
    }

    const std::vector<std::pair<std::string, double>>& getNeighbors(const std::string& node_id) const {
        static const std::vector<std::pair<std::string, double>> empty;
        auto it = adjacency_list.find(node_id);
        return it != adjacency_list.end() ? it->second : empty;
    }

    struct RouteResult {
        std::unordered_map<std::string, double> distances;
        std::unordered_map<std::string, std::string> previous;
    };

    RouteResult shortestPathsFrom(const std::string& source) const {
        RouteResult result;
        if (!hasIntersection(source)) return result;

        const double INF = std::numeric_limits<double>::infinity();
        for (const auto& entry : nodes) {
            result.distances[entry.first] = INF;
        }
        result.distances[source] = 0.0;

        std::unordered_map<std::string, bool> finalized;
        DistanceMinHeap pq;
        pq.push(source, 0.0);

        while (!pq.isEmpty()) {
            DistanceEntry current = pq.extractMin();
            if (finalized[current.node_id]) continue;
            if (current.distance > result.distances[current.node_id]) continue;
            finalized[current.node_id] = true;

            for (const auto& edge : getNeighbors(current.node_id)) {
                const std::string& neighbor = edge.first;
                double edgeWeight = edge.second;
                double candidate = result.distances[current.node_id] + edgeWeight;
                if (candidate < result.distances[neighbor]) {
                    result.distances[neighbor] = candidate;
                    result.previous[neighbor] = current.node_id;
                    pq.push(neighbor, candidate);
                }
            }
        }
        return result;
    }

    static std::vector<std::string> reconstructPath(const RouteResult& result,
                                                     const std::string& source,
                                                     const std::string& destination) {
        std::vector<std::string> path;
        auto distIt = result.distances.find(destination);
        if (distIt == result.distances.end()) return path;
        if (distIt->second == std::numeric_limits<double>::infinity()) return path;

        std::string current = destination;
        path.push_back(current);
        while (current != source) {
            auto prevIt = result.previous.find(current);
            if (prevIt == result.previous.end()) return {};
            current = prevIt->second;
            path.push_back(current);
        }
        std::reverse(path.begin(), path.end());
        return path;
    }

    struct Route {
        std::vector<std::string> path;
        double total_distance;
    };

    Route findShortestRoute(const std::string& source, const std::string& destination) const {
        RouteResult result = shortestPathsFrom(source);
        Route route;
        route.path = reconstructPath(result, source, destination);
        route.total_distance = route.path.empty()
            ? std::numeric_limits<double>::infinity()
            : result.distances.at(destination);
        return route;
    }
};

// ============================================================================
// PHASE 4 (CARRIED FORWARD, UNCHANGED) — 0/1 KNAPSACK TRUCK PACKER
// ============================================================================

class TruckPacker {
public:
    static constexpr int SCALE = 100;

    struct PackingResult {
        std::vector<Order> selected_orders;
        double total_priority_value;
        double total_weight;
    };

    static PackingResult packTruck(const std::vector<Order>& orders, double truck_capacity_kg) {
        const int n = static_cast<int>(orders.size());
        const int capacity = static_cast<int>(std::llround(truck_capacity_kg * SCALE));

        if (capacity < 0) {
            throw std::invalid_argument("TruckPacker::packTruck: truck_capacity_kg must be non-negative");
        }

        std::vector<int> scaledWeight(n);
        std::vector<int> value(n);
        for (int i = 0; i < n; ++i) {
            long long w = std::llround(orders[i].weight * SCALE);
            if (w < 0) throw std::invalid_argument("TruckPacker::packTruck: order weight must be non-negative");
            scaledWeight[i] = static_cast<int>(w);
            value[i] = orders[i].priority_score;
        }

        std::vector<std::vector<int>> dp(n + 1, std::vector<int>(capacity + 1, 0));

        for (int i = 1; i <= n; ++i) {
            for (int w = 0; w <= capacity; ++w) {
                dp[i][w] = dp[i - 1][w];
                if (scaledWeight[i - 1] <= w) {
                    int withOrder = dp[i - 1][w - scaledWeight[i - 1]] + value[i - 1];
                    if (withOrder > dp[i][w]) {
                        dp[i][w] = withOrder;
                    }
                }
            }
        }

        PackingResult result;
        result.total_priority_value = dp[n][capacity];
        result.total_weight = 0.0;

        int w = capacity;
        for (int i = n; i > 0; --i) {
            if (dp[i][w] != dp[i - 1][w]) {
                result.selected_orders.push_back(orders[i - 1]);
                result.total_weight += orders[i - 1].weight;
                w -= scaledWeight[i - 1];
            }
        }
        std::reverse(result.selected_orders.begin(), result.selected_orders.end());

        return result;
    }
};

// ============================================================================
// PHASE 4 (CARRIED FORWARD, UNCHANGED) — MERGE SORT DELIVERY LOGS
// ============================================================================

struct DeliveryLog {
    std::string order_id;
    std::string node_id;
    double timestamp;
    double distance_traveled_km;
};

class DeliveryLogSorter {
private:
    static void merge(std::vector<DeliveryLog>& logs, int left, int mid, int right,
                       std::vector<DeliveryLog>& buffer) {
        int i = left, j = mid, k = left;
        while (i < mid && j < right) {
            if (logs[i].timestamp <= logs[j].timestamp) {
                buffer[k++] = logs[i++];
            } else {
                buffer[k++] = logs[j++];
            }
        }
        while (i < mid)   buffer[k++] = logs[i++];
        while (j < right) buffer[k++] = logs[j++];
        for (int x = left; x < right; ++x) logs[x] = buffer[x];
    }

    static void mergeSortHelper(std::vector<DeliveryLog>& logs, int left, int right,
                                 std::vector<DeliveryLog>& buffer) {
        if (right - left <= 1) return;
        int mid = left + (right - left) / 2;
        mergeSortHelper(logs, left, mid, buffer);
        mergeSortHelper(logs, mid, right, buffer);
        merge(logs, left, mid, right, buffer);
    }

public:
    static void sortByTimestamp(std::vector<DeliveryLog>& logs) {
        if (logs.size() < 2) return;
        std::vector<DeliveryLog> buffer(logs.size());
        mergeSortHelper(logs, 0, static_cast<int>(logs.size()), buffer);
    }
};

// ============================================================================
// PHASE 5 — MICROLOGISTICS SYSTEM: WIRING EVERYTHING TOGETHER
// ============================================================================
// One class owns every Phase 1-4 structure and exposes the operations the
// terminal menu needs. Note the deliberate choice of data structure per
// responsibility:
//   - catalogById (unordered_map)  : O(1) exact-match product lookup by ID
//   - inventory   (InventoryBST)   : O(log n) price RANGE queries
//   - trie        (ProductTrie)    : O(L) prefix autocomplete by name
//   - pendingOrders (OrderMaxHeap) : O(log n) "who's most urgent right now"
//   - cityMap     (CityGraph)      : shortest-route planning via Dijkstra
// Each structure earns its place by being the right tool for a DIFFERENT
// access pattern on the same underlying data — that's the whole point of
// knowing more than one data structure.
// ============================================================================

class MicroLogisticsSystem {
private:
    ProductTrie trie;
    InventoryBST inventory;
    std::unordered_map<std::string, Product> catalogById; // fast ID -> Product lookup
    OrderMaxHeap pendingOrders;
    CityGraph cityMap;
    std::vector<DeliveryLog> deliveryLogs;

    std::string depotNodeId = "DEPOT";
    double truckCapacityKg = 6.0;
    double simulationClock = 480.0;      // simulated minutes since midnight (08:00)
    static constexpr double STOP_HANDLING_MINUTES = 5.0; // loading/unloading time per stop
    int truckCounter = 0;
    int nextOrderId = 1001;

    void addProduct(const Product& p) {
        trie.insert(p.name, p.product_id);
        inventory.insert(p);
        catalogById[p.product_id] = p;
    }

public:
    void seedCityMap() {
        cityMap.addIntersection(depotNodeId, "Central Warehouse (Depot)");
        cityMap.addIntersection("A", "Andheri");
        cityMap.addIntersection("B", "Bandra");
        cityMap.addIntersection("C", "Colaba");
        cityMap.addIntersection("D", "Dadar");
        cityMap.addIntersection("E", "Powai");
        cityMap.addIntersection("F", "Juhu");

        // Two-way streets are just a pair of directed edges in each direction.
        auto twoWay = [this](const std::string& a, const std::string& b, double w) {
            cityMap.addRoad(a, b, w);
            cityMap.addRoad(b, a, w);
        };
        twoWay(depotNodeId, "A", 2.0);
        twoWay(depotNodeId, "C", 3.0);
        twoWay("A", "B", 4.0);
        twoWay("A", "C", 1.0);
        twoWay("C", "B", 1.0);
        twoWay("B", "D", 5.0);
        twoWay("C", "D", 8.0);
        twoWay("D", "E", 3.0);
        twoWay("D", "F", 6.0);
    }

    void seedCatalog() {
        addProduct({"P001", "Laptop", 999.99, 2.1});
        addProduct({"P002", "Laptop Stand", 29.99, 0.8});
        addProduct({"P003", "Lamp", 15.50, 1.2});
        addProduct({"P004", "Wireless Mouse", 15.50, 0.1});
        addProduct({"P005", "4K Monitor", 199.99, 4.5});
        addProduct({"P006", "Mechanical Keyboard", 45.00, 0.9});
        addProduct({"P007", "Laptop Sleeve", 19.99, 0.3});
        addProduct({"P008", "Desk Lamp Pro", 35.00, 1.5});
    }

    void seedOrders() {
        pendingOrders.push({"ORD-1001", "P001", "B", 5, 2.1});
        pendingOrders.push({"ORD-1002", "P005", "E", 9, 4.5});
        pendingOrders.push({"ORD-1003", "P003", "C", 3, 1.2});
        pendingOrders.push({"ORD-1004", "P006", "D", 7, 0.9});
        pendingOrders.push({"ORD-1005", "P004", "A", 2, 0.1});
        pendingOrders.push({"ORD-1006", "P002", "F", 6, 0.8});
        nextOrderId = 1007;
    }

    // ---- Menu operation 1: ProductTrie ----------------------------------
    void searchProducts(const std::string& prefix) const {
        auto results = trie.autocomplete(prefix);
        if (results.empty()) {
            std::cout << "No products match prefix \"" << prefix << "\".\n";
            return;
        }
        std::cout << "Matches for \"" << prefix << "\":\n";
        for (const auto& r : results) std::cout << "  - " << r << "\n";
    }

    // ---- Menu operation 2: InventoryBST ----------------------------------
    void inventoryRangeQuery(double minPrice, double maxPrice) const {
        auto results = inventory.rangeQuery(minPrice, maxPrice);
        if (results.empty()) {
            std::cout << "No products priced between Rs." << minPrice << " and Rs." << maxPrice << ".\n";
            return;
        }
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "Products priced Rs." << minPrice << " - Rs." << maxPrice
                  << " (" << inventory.distinctPriceCount() << " distinct price points in catalog):\n";
        for (const auto& p : results) {
            std::cout << "  " << p.product_id << "  " << std::left << std::setw(22) << p.name
                       << "Rs." << p.price << "  (" << p.weight << " kg)\n";
        }
    }

    // ---- Menu operation 3: OrderMaxHeap ----------------------------------
    bool placeOrder(const std::string& productId, const std::string& destinationId, int priority) {
        auto it = catalogById.find(productId);
        if (it == catalogById.end()) {
            std::cout << "Unknown product ID: " << productId << "\n";
            return false;
        }
        if (!cityMap.hasIntersection(destinationId)) {
            std::cout << "Unknown destination intersection: " << destinationId << "\n";
            return false;
        }

        Order newOrder;
        newOrder.order_id = "ORD-" + std::to_string(nextOrderId++);
        newOrder.product_id = productId;
        newOrder.destination_node_id = destinationId;
        newOrder.priority_score = priority;
        newOrder.weight = it->second.weight;

        pendingOrders.push(newOrder);
        std::cout << "Placed " << newOrder.order_id << " (" << it->second.name << " -> "
                   << cityMap.getName(destinationId) << ", priority " << priority
                   << "). Pending queue size: " << pendingOrders.size() << "\n";
        return true;
    }

    // ---- Menu operation 4: TruckPacker (0/1 Knapsack) + Dijkstra --------
    void dispatchNextTruck() {
        if (pendingOrders.isEmpty()) {
            std::cout << "No pending orders to dispatch.\n";
            return;
        }

        // Drain the whole priority queue into a plain vector so the
        // knapsack solver can weigh every waiting order at once.
        std::vector<Order> candidates;
        std::vector<Order> oversized;
        while (!pendingOrders.isEmpty()) {
            Order o = pendingOrders.extractMax();
            if (o.weight > truckCapacityKg) {
                oversized.push_back(o); // can never fit THIS fleet's trucks
            } else {
                candidates.push_back(o);
            }
        }

        for (const auto& o : oversized) {
            std::cout << "  [DROPPED] " << o.order_id << " (" << o.weight << " kg) exceeds the "
                      << truckCapacityKg << " kg truck capacity and can never be dispatched.\n";
        }

        if (candidates.empty()) {
            std::cout << "No dispatchable orders remain after filtering oversized ones.\n";
            return;
        }

        auto packing = TruckPacker::packTruck(candidates, truckCapacityKg);

        std::cout << std::fixed << std::setprecision(2);
        std::cout << "\n--- Truck #" << (++truckCounter) << " Dispatch ---\n";
        std::cout << "Capacity: " << truckCapacityKg << " kg | Loaded: " << packing.total_weight
                   << " kg | Total priority value delivered: " << packing.total_priority_value << "\n\n";

        // Mark which candidates were actually selected, so we know which
        // ones to re-queue for the NEXT truck.
        std::vector<bool> selected(candidates.size(), false);
        for (const auto& sel : packing.selected_orders) {
            for (size_t i = 0; i < candidates.size(); ++i) {
                if (!selected[i] && candidates[i].order_id == sel.order_id) { selected[i] = true; break; }
            }
        }

        for (const auto& order : packing.selected_orders) {
            auto route = cityMap.findShortestRoute(depotNodeId, order.destination_node_id);
            if (route.path.empty()) {
                std::cout << "  [WARN] " << order.order_id << " -> " << order.destination_node_id
                           << " is unreachable from the depot; skipping.\n";
                continue;
            }

            DeliveryLog log;
            log.order_id = order.order_id;
            log.node_id = order.destination_node_id;
            log.timestamp = simulationClock;
            log.distance_traveled_km = route.total_distance;
            deliveryLogs.push_back(log);

            std::cout << "  " << order.order_id << " (priority " << order.priority_score << ", "
                       << order.weight << " kg) -> " << cityMap.getName(order.destination_node_id) << "\n"
                       << "      route: ";
            for (size_t i = 0; i < route.path.size(); ++i) {
                std::cout << route.path[i];
                if (i + 1 < route.path.size()) std::cout << " -> ";
            }
            std::cout << "  (" << route.total_distance << " km)  dispatched @ t=" << simulationClock << "\n";

            simulationClock += route.total_distance + STOP_HANDLING_MINUTES;
        }

        int requeued = 0;
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (!selected[i]) {
                pendingOrders.push(candidates[i]);
                ++requeued;
            }
        }
        if (requeued > 0) {
            std::cout << "\n  " << requeued << " order(s) held back for the next truck.\n";
        }
    }

    // ---- Menu operation 5: DeliveryLogSorter (Merge Sort) ----------------
    void viewDeliveryLogs() {
        if (deliveryLogs.empty()) {
            std::cout << "No deliveries logged yet — dispatch a truck first.\n";
            return;
        }
        DeliveryLogSorter::sortByTimestamp(deliveryLogs);

        std::cout << "\n--- Delivery Log (chronological) ---\n";
        std::cout << std::left << std::setw(12) << "Order" << std::setw(24) << "Destination"
                   << std::setw(10) << "Time" << "Distance (km)\n";
        std::cout << std::fixed << std::setprecision(1);
        for (const auto& log : deliveryLogs) {
            std::cout << std::left << std::setw(12) << log.order_id
                       << std::setw(24) << cityMap.getName(log.node_id)
                       << std::setw(10) << log.timestamp
                       << log.distance_traveled_km << "\n";
        }
    }

    // ---- Menu operation 6: CityGraph -------------------------------------
    void viewCityMap() const {
        std::cout << "\n--- City Map (" << cityMap.intersectionCount() << " intersections) ---\n";
        for (const auto& id : cityMap.getAllNodeIds()) {
            std::cout << "  " << std::left << std::setw(8) << id << cityMap.getName(id) << "\n";
        }
    }

    // ---- Menu operation 7 ----------------------------------------------
    size_t pendingQueueSize() const { return pendingOrders.size(); }
};

// ============================================================================
// MAIN — TERMINAL SIMULATION LOOP
// ============================================================================

static void printMenu() {
    std::cout << "\n===================================================\n"
                 " MicroLogistics: Smart City Delivery Engine\n"
                 "===================================================\n"
                 " 1. Search Products (Autocomplete)\n"
                 " 2. Inventory Price Range Query\n"
                 " 3. Place a New Order\n"
                 " 4. Dispatch Next Truck (Knapsack + Dijkstra)\n"
                 " 5. View Delivery Logs (Merge Sort)\n"
                 " 6. View City Map\n"
                 " 7. View Pending Queue Size\n"
                 " 0. Exit\n"
                 "Choose an option: ";
}

int main() {
    MicroLogisticsSystem system;
    system.seedCityMap();
    system.seedCatalog();
    system.seedOrders();

    std::cout << "MicroLogistics booted. City map, product catalog, and today's\n"
                 "opening order queue have been loaded.\n";

    bool running = true;
    while (running) {
        printMenu();
        int choice = -1;
        if (!(std::cin >> choice)) {
            if (std::cin.eof()) {
                std::cout << "\nEnd of input stream (Ctrl+D) detected. Exiting.\n";
                break;
            }
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            std::cout << "Invalid input — please enter a number.\n";
            continue;
        }

        switch (choice) {
            case 1: {
                std::cout << "Enter search prefix: ";
                std::string prefix;
                std::getline(std::cin >> std::ws, prefix);
                system.searchProducts(prefix);
                break;
            }
            case 2: {
                double minP, maxP;
                std::cout << "Enter min price: ";
                std::cin >> minP;
                std::cout << "Enter max price: ";
                std::cin >> maxP;
                if (std::cin.fail() || minP < 0 || maxP < 0) {
                    std::cin.clear();
                    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
                    std::cout << "Invalid price input. Prices must be positive numbers.\n";
                    break;
                }
                system.inventoryRangeQuery(minP, maxP);
                break;
            }
            case 3: {
                std::string productId, destId;
                int priority;
                std::cout << "Enter product ID (e.g. P001): ";
                std::cin >> productId;
                for (auto& c : productId) c = std::toupper(c);
                std::cout << "Enter destination intersection ID (e.g. A, B, C, D, E, F): ";
                std::cin >> destId;
                for (auto& c : destId) c = std::toupper(c);
                std::cout << "Enter priority score (1-10, higher = more VIP): ";
                std::cin >> priority;
                if (std::cin.fail() || priority < 1 || priority > 10) {
                    std::cin.clear();
                    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
                    std::cout << "Invalid priority. Please enter a number between 1 and 10.\n";
                    break;
                }
                system.placeOrder(productId, destId, priority);
                break;
            }
            case 4:
                system.dispatchNextTruck();
                break;
            case 5:
                system.viewDeliveryLogs();
                break;
            case 6:
                system.viewCityMap();
                break;
            case 7:
                std::cout << "Pending orders in queue: " << system.pendingQueueSize() << "\n";
                break;
            case 0:
                std::cout << "Shutting down MicroLogistics. Bye have a nice day!\n";
                running = false;
                break;
            default:
                std::cout << "Unknown option. Please choose a number from the menu.\n";
        }
    }

    return 0;
}
