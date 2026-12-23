# Design note (due week 1)

## Data structures

The baseline matching engine (`ob::OrderBook`) separates order matching from input parsing and output formatting.   
Prices are represented as integer ticks (`int64_t`) and quantities as positive integers (`uint64_t`).

- **Bid book (`std::map<Price, PriceLevel, std::greater<Price>>`)**: Stores active buy price levels in descending order so `begin()` always contains the highest bid price.
- **Ask book (`std::map<Price, PriceLevel, std::less<Price>>`)**: Stores active sell price levels in ascending order so `begin()` always contains the lowest ask price.
- **Price level (`PriceLevel`)**: Holds a queue (`std::list<Order>`) of resting orders at that price so that between two orders at same price level, earlier order is given a higher priority, along with a cached `total_qty`. `std::list` provides stable iterators so an order can be cancelled from the middle of a queue in $O(1)$ without invalidating other iterators, and caching `total_qty` allows `P,depth` queries and `FOK` liquidity checks to read level totals without traversing the queue.
- **Active order lookup (`std::unordered_map<OrderId, OrderLoc>`)**: Maps each active resting `OrderId` to its side, price, and `std::list<Order>::iterator` for direct access during `Cancel` and `Modify`.
- **Used ID tracking (`std::unordered_set<OrderId>`)**: Records every accepted `OrderId` (including cancelled, fully filled, and unfilled `Market`/`IOC`/`FOK` orders) so reused IDs are rejected with `REJECT,id,DUPLICATE`.
- **Event output**: Engine operations emit structured `Event` records (`ACCEPT`, `TRADE`, `CANCEL`, `REJECT`, and `BID`/`ASK` depth entries) to the caller rather than writing to `stdout`.

## Order types & modify behavior

All incoming order types share a common matching path (`execute_order`) after validation in `new_order`:

- **Limit**: Matches against crossing opposite-side levels by price-time priority and rests any unfilled remainder at its limit price.
- **Market**: Requires `price == 0`. Matches against opposite-side levels at any price and emits `CANCEL` for any unfilled remainder.
- **IOC**: Matches up to its limit price and emits `CANCEL` for any unfilled remainder without resting in the book.
- **FOK**: Scans opposite-side price levels within the limit price using cached `total_qty` values before executing any trades. If available quantity is less than requested quantity, emits `CANCEL` with no trades and leaves the book unchanged; otherwise matches completely.
- **Modify**: Rejects unknown IDs (`UNKNOWN`) and non-positive price or quantity (`INVALID`). Reducing or keeping quantity at the same price updates the order and level `total_qty` in place, preserving queue priority. Changing price or increasing quantity removes the resting order (dropping empty levels) and re-executes it as a `Limit` order, losing priority and matching immediately if it crosses.

## Complexity per operation

$P$ is the number of active price levels on a side.  
$K$ is the number of trades executed by an incoming order.  
$L$ is the number of opposite-side price levels scanned within the limit price during a `FOK` check.  
$D$ is the requested depth in `P,depth`.

| Operation | Time complexity | Notes |
| :--- | :--- | :--- |
| **New non matching Limit** | $O(\log P)$ | Map lookup + $O(1)$ list push-back and hash insert |
| **New matching Limit** | $O(K + \log P)$ | $O(1)$ per fill at `begin()`, plus $O(\log P)$ if remainder rests |
| **Market** | $O(K)$ | Sweeps from `begin()`; $O(1)$ per erased empty level (amortized) and hash erase |
| **IOC** | $O(K)$ | Same as `Market`, stopping once price no longer crosses; cancels remainder |
| **FOK** | $O(L + K)$ | Pre-scans up to $L$ levels using cached `total_qty`, then matches or cancels |
| **Cancel** | Amortized $O(1)$ (worst case $O(\log P)$) | Lookup in unordered map + $O(1)$ `std::list::erase`. $O(\log P)$ only if price level becomes empty. |
| **Modify (same price, qty <= old_qty)** | Amortized $O(\log P)$ | Hash lookup + level lookup to adjust `total_qty`; preserves queue position |
| **Modify (price change or qty > old_qty)** | $O(K + \log P)$ | Removes resting order, then runs `execute_order` as a `Limit` order |
| **Query** | $O(D)$ | Walks up to `D` best levels per side using cached `total_qty` |

## Invariants & baseline trade-offs

- **Invariants**:   
-`best_bid < best_ask`  
-`(traded + cancelled + resting) = submitted` quantity  
-`ACCEPT,id` is emitted before any `TRADE` or `CANCEL` events for that command.  
-A rejected `FOK` order (insufficient liquidity) emits no `TRADE` events and does not mutate the book.  
-A `Modify` that reduces or keeps quantity at the same price preserves queue priority; changing price or increasing quantity loses priority.
- **Trade-offs**: `std::map` performs heap allocations and `std::list` performs pointer chasing, which hurts cache locality under heavy load.  
`seen_ids_` and `orders_` also perform two separate hash lookups per accepted order.  
This can be improved by using contiguous memory structures like vector even if it provides a worse theoretical Big-O Complexity.
