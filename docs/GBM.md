# Geometric Brownian Motion Implementation

## 1. Mathematical Background
Geometric Brownian Motion (GBM) is a standard mathematical model used to simulate the price paths of financial assets. The continuous-time stochastic differential equation is formulated as:
dS = μ * S * dt + σ * S * dW
* **Drift (μ):** The deterministic trend or expected return of the asset over time.
* **Volatility (σ):** The stochastic component representing the standard deviation of returns.
* **Wiener Process (dW):** Represents Brownian motion, providing the random shocks to the price path.
GBM is chosen for stock prices because it ensures prices remain positive (due to the proportional nature of the changes) and models the log-normal distribution of asset returns observed in real markets.

## 2. Implementation Details
Because software operates in discrete time, we approximate the continuous SDE. We define a high-frequency time step dt = 0.001.
* **Box-Muller Transform:** To generate the random shocks (dW), we require numbers drawn from a standard normal distribution. We implemented a custom Box-Muller transform, which takes two independent uniformly distributed random variables (U1, U2) and produces a normally distributed variable Z. We scale this by the square root of dt to calculate dW.
* **Parameter Selection:** Symbols are initialized with diverse parameters to simulate a heterogeneous market. Prices start between ₹100 and ₹5000. Drift (μ) is randomized between -0.05 and +0.05, while volatility (σ) ranges from 0.01 to 0.06.

## 3. Realism Considerations
* **Bid-Ask Spread:** Instead of hardcoding static spreads, the spread is dynamically calculated as a randomized percentage (0.05% to 0.2%) of the current simulated mid-price. This mirrors real-world microstructure where higher-priced assets naturally have wider absolute spreads.
* **Message Ratios:** The generator outputs roughly 70% Quote updates and 30% Trade executions, reflecting the reality that order book updates vastly outnumber actual filled trades in electronic markets.
