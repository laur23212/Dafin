.pragma library

// Dafin: where a donation can go. EDIT THIS FILE to change an address, a link or a coin; the
// donation window (DonateDialog.qml) is drawn entirely from it.
//
// Only proper names live here (coin, network, address). Every sentence the user reads is in
// DonateDialog.qml so it can be translated. tests/qml/donate/tst_donate.qml pins every address
// character for character, so a stray edit here fails the test.
//
// `network` is the blockchain the address belongs to. A coin sent on a different network than
// the one named may never arrive, which is why the window spells the network out per row.
// `onNetwork` is true when the coin is not that network's own coin (ETH on Base, USDC on
// Solana...): the row title then reads "ETH on Base" and a small badge of the network sits on
// the coin's icon.

// Stripe is listed first in the window, PayPal under it.
var stripeUrl = "https://buy.stripe.com/9B600i60CeS4gMB04D9R601"
var stripeShown = "buy.stripe.com/9B600i60CeS4gMB04D9R601"

var paypalUrl = "https://www.paypal.com/ncp/payment/753HK9VYMA6W2"
// What the link shows: the address without "https://www.", so it fits on one line.
var paypalShown = "paypal.com/ncp/payment/753HK9VYMA6W2"

var coins = [
    { id: "btc", symbol: "BTC", coin: "Bitcoin", network: "Bitcoin", onNetwork: false,
      icon: "bitcoin", badge: "",
      address: "39tW1GY6ucgrwHs5wZpdxHHhKZSoez4kix" },
    { id: "eth-base", symbol: "ETH", coin: "Ethereum (ETH)", network: "Base", onNetwork: true,
      icon: "ethereum", badge: "base",
      address: "0x6D5f9892aa4aF1551094fb6ff3eC7533DE045b0E" },
    { id: "usdc-eth", symbol: "USDC", coin: "USDC (US dollar stablecoin)", network: "Ethereum", onNetwork: true,
      icon: "usdc", badge: "ethereum",
      address: "0x6BcF68e14Bc067CB4E971767FC5F89679279510F" },
    { id: "usdc-sol", symbol: "USDC", coin: "USDC (US dollar stablecoin)", network: "Solana", onNetwork: true,
      icon: "usdc", badge: "solana",
      address: "HaPci2zi1V4f6L7JeLZWF47c7FfuNnA4iCqsCpvJTpXR" },
    { id: "sol", symbol: "SOL", coin: "Solana", network: "Solana", onNetwork: false,
      icon: "solana", badge: "",
      address: "6Ta3iVYtAdG8bHdwSsFCEeqW8LUofcrtFYSyEiVR6weZ" },
    { id: "doge", symbol: "DOGE", coin: "Dogecoin", network: "Dogecoin", onNetwork: false,
      icon: "dogecoin", badge: "",
      address: "DScjfy5AaFAnctsxpZcjo6GkgM4dpYcKWS" },
    // The address is a 0x address; the donation file only says "BNB", which is the BNB Smart
    // Chain (BEP-20) coin. Change `network` here if the wallet is meant for another BNB chain.
    { id: "bnb", symbol: "BNB", coin: "BNB", network: "BNB Smart Chain (BSC)", onNetwork: false,
      icon: "bnb", badge: "",
      address: "0x7F8677D9D18C215E5D70C8CDb94be5F038CF14bE" }
]
