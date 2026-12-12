import QtQuick
import QtTest
import "../../../src/qml/components/dialogs/DonationOptions.js" as Donations

// A wrong character in a wallet address sends a donation to the wrong place for good, so every
// address and the Stripe and PayPal links are pinned here character for character (taken from Donations.docx;
// the Stripe link as the creator sent it).
// If you change an address on purpose, change it in DonationOptions.js and here.
TestCase {
    name: "DonationOptions"

    readonly property var expected: ({
        "btc": "39tW1GY6ucgrwHs5wZpdxHHhKZSoez4kix",
        "eth-base": "0x6D5f9892aa4aF1551094fb6ff3eC7533DE045b0E",
        "usdc-eth": "0x6BcF68e14Bc067CB4E971767FC5F89679279510F",
        "usdc-sol": "HaPci2zi1V4f6L7JeLZWF47c7FfuNnA4iCqsCpvJTpXR",
        "sol": "6Ta3iVYtAdG8bHdwSsFCEeqW8LUofcrtFYSyEiVR6weZ",
        "doge": "DScjfy5AaFAnctsxpZcjo6GkgM4dpYcKWS",
        "bnb": "0x7F8677D9D18C215E5D70C8CDb94be5F038CF14bE"
    })

    function test_stripeLink() {
        compare(Donations.stripeUrl, "https://buy.stripe.com/9B600i60CeS4gMB04D9R601")
        compare("https://" + Donations.stripeShown, Donations.stripeUrl)
    }

    function test_paypalLink() {
        compare(Donations.paypalUrl, "https://www.paypal.com/ncp/payment/753HK9VYMA6W2")
        verify(Donations.paypalUrl.indexOf(Donations.paypalShown) > 0)
    }

    function test_everyAddressIsExact() {
        compare(Donations.coins.length, 7)
        for (let i = 0; i < Donations.coins.length; ++i) {
            const c = Donations.coins[i]
            compare(c.address, expected[c.id], c.id)
        }
    }

    function test_everyCoinNamesItsNetworkAndIcon() {
        const seen = {}
        for (let i = 0; i < Donations.coins.length; ++i) {
            const c = Donations.coins[i]
            verify(!seen[c.id], "duplicate id " + c.id)
            seen[c.id] = true
            verify(c.network.length > 0, c.id + " has no network")
            verify(c.icon.length > 0, c.id + " has no icon")
            // A coin that lives on another network shows that network's badge, and only then.
            compare(c.badge.length > 0, c.onNetwork, c.id)
        }
    }
}
