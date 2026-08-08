# MicroLogistics: Smart City Delivery Engine

MicroLogistics is a terminal-based C++ simulation that models a highly optimized, smart city delivery engine. It serves as a practical demonstration of integrating multiple core data structures and algorithms to solve different aspects of a logistics pipeline efficiently.

## 🚀 Features & Architecture

The system uses specific, purpose-built data structures to handle the different data access patterns required by a modern delivery network. 

1. **Product Search Autocomplete** 
   - **Data Structure:** Prefix Trie
   - **Time Complexity:** $O(L)$ where $L$ is the length of the search prefix.
   - **Description:** Enables instant, real-time prefix matching for product names.

2. **Inventory Price Range Queries**
   - **Data Structure:** Binary Search Tree (BST)
   - **Time Complexity:** $O(\log n + k)$ where $n$ is the number of distinct price points and $k$ is the number of matching items.
   - **Description:** Maintains products sorted by price, allowing users to query all items that fall within a specific minimum and maximum price range.

3. **Pending Order Management**
   - **Data Structure:** Max Priority Queue (Max-Heap)
   - **Time Complexity:** $O(\log n)$ for extraction and insertion.
   - **Description:** Orders are assigned priority scores. The heap ensures the most urgent, VIP orders are always pushed to the front of the queue to be dispatched first.

4. **Optimal Truck Packing**
   - **Algorithm:** 0/1 Knapsack (Dynamic Programming)
   - **Time Complexity:** $O(n \cdot W)$ where $n$ is the number of pending orders and $W$ is the truck capacity limit.
   - **Description:** When dispatching a truck, the engine evaluates all pending orders to maximize the total delivered priority score without exceeding the physical weight capacity of the truck.

5. **City Routing & Dispatch**
   - **Algorithm:** Dijkstra's Algorithm (Using a Min-Heap)
   - **Time Complexity:** $O((V + E) \log V)$ where $V$ is intersections and $E$ is roads.
   - **Description:** The city map is modeled as a weighted graph. Once a truck is packed, Dijkstra's algorithm finds the absolute shortest route from the central warehouse depot to each destination intersection.

6. **Delivery Log Sorting**
   - **Algorithm:** Merge Sort
   - **Time Complexity:** $O(n \log n)$
   - **Description:** Dispatched orders generate delivery logs with simulated timestamps. Merge sort is used to display the logs in strict chronological order.

## 🛠️ Compilation & Execution

The project is entirely self-contained within `MicroLogistics_Merged.cpp` and requires a C++17 compliant compiler.

**To compile:**
```bash
g++ -std=c++17 -Wall -O2 MicroLogistics_Merged.cpp -o micrologistics
```

**To run the simulation:**
```bash
./micrologistics
```

## 🎮 Terminal Interface

When the simulation boots, it pre-loads the city map, seeds the product catalog, and initializes today's opening order queue. You will be presented with a menu-driven interface:

```text
===================================================
 MicroLogistics: Smart City Delivery Engine
===================================================
 1. Search Products (Autocomplete)
 2. Inventory Price Range Query
 3. Place a New Order
 4. Dispatch Next Truck (Knapsack + Dijkstra)
 5. View Delivery Logs (Merge Sort)
 6. View City Map
 7. View Pending Queue Size
 0. Exit
```

Select a number and follow the prompts to simulate the real-time logistics engine.
