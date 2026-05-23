/**
 * Hospital Blood Bank Automation System - Dashboard controller
 */

document.addEventListener('DOMContentLoaded', () => {
    // Form and input selectors
    const addUnitForm = document.getElementById('add-unit-form');
    const bgSelect = document.getElementById('unit-blood-group');
    const compSelect = document.getElementById('unit-component');
    const volInput = document.getElementById('unit-volume');
    const donorSelect = document.getElementById('unit-donor');
    const colDateInput = document.getElementById('unit-col-date');
    const expDateInput = document.getElementById('unit-exp-date');
    const locInput = document.getElementById('unit-location');
    const inventoryTbody = document.getElementById('inventory-list-tbody');

    // Set today's date as default collection date
    const today = new Date().toISOString().split('T')[0];
    colDateInput.value = today;

    // Helper to calculate expiry date based on components
    function updateExpiryDate() {
        if (!colDateInput.value) return;
        
        const colDate = new Date(colDateInput.value);
        const component = compSelect.value;
        let shelfLifeDays = 35; // Whole Blood & Packed RBC default

        if (component === 'Platelets') {
            shelfLifeDays = 5;
        } else if (component === 'Plasma' || component === 'Cryoprecipitate') {
            shelfLifeDays = 365;
        }

        const expDate = new Date(colDate);
        expDate.setDate(colDate.getDate() + shelfLifeDays);
        expDateInput.value = expDate.toISOString().split('T')[0];
    }

    // Auto update expiry date on changes
    colDateInput.addEventListener('change', updateExpiryDate);
    compSelect.addEventListener('change', updateExpiryDate);
    updateExpiryDate(); // initial calculation

    /**
     * Updates the main dashboard cards with new inventory data.
     */
    function updateInventoryCards(summary) {
        const groups = ["A+", "A-", "B+", "B-", "AB+", "AB-", "O+", "O-"];
        groups.forEach(group => {
            const count = summary[group] || 0;
            const countElement = document.getElementById(`count-${group}`);
            const cardElement = document.getElementById(`card-${group}`);
            
            if (countElement) countElement.innerText = count;
            
            // Highlight low stock triggers
            if (cardElement) {
                if (count < 5) {
                    cardElement.classList.add('low-stock');
                } else {
                    cardElement.classList.remove('low-stock');
                }
            }
        });
    }

    // Listen to real-time inventory polling updates
    document.addEventListener('inventoryUpdate', (e) => {
        const data = e.detail;
        if (data && data.summary) {
            updateInventoryCards(data.summary);
        }
    });

    /**
     * Loads the raw inventory records table.
     */
    async function loadInventoryLog() {
        try {
            const response = await apiRequest('/api/inventory');
            if (!response || !response.ok) return;

            const items = await response.json();
            inventoryTbody.innerHTML = '';

            if (items.length === 0) {
                inventoryTbody.innerHTML = '<tr><td colspan="5" style="text-align: center; color: var(--cream-dim);">Zero units logged.</td></tr>';
                return;
            }

            items.forEach(unit => {
                const tr = document.createElement('tr');
                
                // Status badge styling
                let badgeClass = 'badge-available';
                if (unit.status === 'Dispensed') badgeClass = 'badge-dispensed';
                if (unit.status === 'Expired' || unit.status === 'Discarded') badgeClass = 'badge-expired';

                tr.innerHTML = `
                    <td>${unit.unit_id}</td>
                    <td class="text-glow">${unit.blood_group}</td>
                    <td>${unit.component_type}</td>
                    <td>${unit.expiry_date}</td>
                    <td><span class="badge ${badgeClass}">${unit.status}</span></td>
                `;
                inventoryTbody.appendChild(tr);
            });
        } catch (err) {
            console.error('Error fetching inventory log:', err);
        }
    }

    /**
     * Loads eligible donors to select for registration profiles.
     */
    async function loadDonors() {
        try {
            const response = await apiRequest('/api/donors');
            if (!response || !response.ok) return;

            const donors = await response.json();
            donorSelect.innerHTML = '<option value="-1">-- SELECT DONOR --</option>';

            // Filter for only eligible donors
            const eligibleDonors = donors.filter(d => d.is_eligible);

            eligibleDonors.forEach(donor => {
                const opt = document.createElement('option');
                opt.value = donor.donor_id;
                opt.innerText = `${donor.full_name} (${donor.blood_group})`;
                donorSelect.appendChild(opt);
            });
        } catch (err) {
            console.error('Error fetching donors:', err);
        }
    }

    // Submit Log New Unit Form
    addUnitForm.addEventListener('submit', async (e) => {
        e.preventDefault();

        const payload = {
            blood_group: bgSelect.value,
            component_type: compSelect.value,
            volume_ml: parseInt(volInput.value),
            collection_date: colDateInput.value,
            expiry_date: expDateInput.value,
            donor_id: parseInt(donorSelect.value),
            storage_location: locInput.value.trim()
        };

        logToConsole(`Registering unit of ${payload.blood_group}...`, 'info');

        try {
            const response = await apiRequest('/api/inventory', {
                method: 'POST',
                body: JSON.stringify(payload)
            });

            if (response && response.ok) {
                logToConsole(`SUCCESS: Registered blood unit of group ${payload.blood_group}`, 'success');
                addUnitForm.reset();
                colDateInput.value = today;
                updateExpiryDate();
                
                // Reload list logs & trigger dynamic polling updates
                loadInventoryLog();
                pollInventory();
            } else {
                const err = await response.json();
                logToConsole(`ERROR: ${err.error || 'Failed to submit unit'}`, 'warning');
            }
        } catch (err) {
            logToConsole('CRITICAL: Server submission rejected.', 'warning');
        }
    });

    // Initial triggers on load
    loadInventoryLog();
    loadDonors();
});
