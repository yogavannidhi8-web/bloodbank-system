/**
 * Hospital Blood Bank Automation System - Transactions Controller & Dispense Wizard
 */

document.addEventListener('DOMContentLoaded', () => {
    // Wizard Steps Visualizer
    const step1Visual = document.getElementById('step1-visual');
    const step2Visual = document.getElementById('step2-visual');
    const step3Visual = document.getElementById('step3-visual');

    // Wizard Content Containers
    const step1Content = document.getElementById('wizard-step-1');
    const step2Content = document.getElementById('wizard-step-2');
    const step3Content = document.getElementById('wizard-step-3');

    // Step 1: Select Recipient Elements
    const patientSearch = document.getElementById('patient-search');
    const patientSelectionList = document.getElementById('patient-selection-list');
    const nextToStep2Btn = document.getElementById('next-to-step2');

    // Step 2: Select Blood Unit Elements
    const recipientSummary = document.getElementById('wizard-recipient-summary');
    const bloodSelectionList = document.getElementById('blood-selection-list');
    const backToStep1Btn = document.getElementById('back-to-step1');
    const nextToStep3Btn = document.getElementById('next-to-step3');

    // Step 3: Confirm Infusion Elements
    const confirmRecipientText = document.getElementById('confirm-recipient-text');
    const confirmUnitText = document.getElementById('confirm-unit-text');
    const dispenseForm = document.getElementById('dispense-form');
    const dispenseNotes = document.getElementById('dispense-notes');
    const backToStep2Btn = document.getElementById('back-to-step2');
    const executeDispenseBtn = document.getElementById('execute-dispense-btn');

    // General Control Buttons
    const resetWizardBtn = document.getElementById('reset-wizard-btn');

    // Historical Table Element
    const transactionsTbody = document.getElementById('transactions-table-tbody');

    // Wizard State
    let allRecipients = [];
    let allInventory = [];
    let selectedRecipient = null;
    let selectedUnit = null;

    /**
     * Initial Setup & Loading
     */
    async function init() {
        await fetchRecipients();
        await fetchTransactions();
    }

    /**
     * Fetch all patients/recipients
     */
    async function fetchRecipients() {
        try {
            const response = await apiRequest('/api/recipients');
            if (response && response.ok) {
                allRecipients = await response.json();
                renderRecipients(allRecipients);
            }
        } catch (err) {
            console.error('Failed to fetch recipients:', err);
        }
    }

    /**
     * Render the recipient list in Step 1
     */
    function renderRecipients(recipients) {
        patientSelectionList.innerHTML = '';

        if (recipients.length === 0) {
            patientSelectionList.innerHTML = `
                <div style="padding: 15px; text-align: center; color: var(--cream-dim);">
                    No patients matching current criteria.
                </div>
            `;
            return;
        }

        recipients.forEach(recip => {
            const item = document.createElement('div');
            item.className = 'selection-item';
            if (selectedRecipient && selectedRecipient.recipient_id === recip.recipient_id) {
                item.classList.add('selected');
            }

            // Determine urgency text status styling
            let urgencyBadge = `<span class="badge badge-normal">${recip.urgency}</span>`;
            if (recip.urgency === 'Urgent') {
                urgencyBadge = `<span class="badge badge-urgent">${recip.urgency}</span>`;
            } else if (recip.urgency === 'Critical') {
                urgencyBadge = `<span class="badge badge-critical">${recip.urgency}</span>`;
            }

            item.innerHTML = `
                <div>
                    <div class="text-glow" style="font-weight: bold; font-size: 1.1rem;">${recip.full_name}</div>
                    <div style="font-size: 0.8rem; color: var(--cream-dim);">
                        ID: ${recip.recipient_id} | Ward: ${recip.ward || 'N/A'} | Attending: ${recip.attending_doctor || 'N/A'}
                    </div>
                </div>
                <div style="text-align: right; display: flex; flex-direction: column; align-items: flex-end; gap: 4px;">
                    <span class="text-gold" style="font-weight: bold; font-size: 1.2rem;">${recip.blood_group}</span>
                    ${urgencyBadge}
                </div>
            `;

            // Click listener
            item.addEventListener('click', () => {
                // Clear selected class from other siblings
                const items = patientSelectionList.querySelectorAll('.selection-item');
                items.forEach(i => i.classList.remove('selected'));

                // Select current
                selectedRecipient = recip;
                item.classList.add('selected');
                nextToStep2Btn.disabled = false;
            });

            patientSelectionList.appendChild(item);
        });
    }

    /**
     * Filter patients in step 1 on typing
     */
    patientSearch.addEventListener('input', () => {
        const query = patientSearch.value.toLowerCase().trim();
        const filtered = allRecipients.filter(recip => 
            recip.full_name.toLowerCase().includes(query) ||
            recip.blood_group.toLowerCase().includes(query) ||
            (recip.ward && recip.ward.toLowerCase().includes(query))
        );
        renderRecipients(filtered);
    });

    /**
     * Step 1 to Step 2 Navigation
     */
    nextToStep2Btn.addEventListener('click', async () => {
        if (!selectedRecipient) return;

        // Visual step indicators update
        step1Visual.classList.remove('active');
        step1Visual.classList.add('completed');
        step2Visual.classList.add('active');

        // Toggle content views
        step1Content.style.display = 'none';
        step2Content.style.display = 'block';

        // Update step 2 recipient overview summary text
        recipientSummary.innerText = `${selectedRecipient.full_name} [Group: ${selectedRecipient.blood_group}]`;

        // Fetch and load compatible units
        await fetchCompatibleBloodUnits();
    });

    /**
     * Fetch and filter compatible units matching recipient's blood group exactly
     */
    async function fetchCompatibleBloodUnits() {
        bloodSelectionList.innerHTML = `
            <div style="padding: 15px; text-align: center; color: var(--cream-dim);">
                Fetching inventory data...
            </div>
        `;

        try {
            const response = await apiRequest('/api/inventory');
            if (response && response.ok) {
                allInventory = await response.json();
                
                // Enforce exact matching compatibility for clinical safety
                const compatibleUnits = allInventory.filter(unit => 
                    unit.status === 'Available' && 
                    unit.blood_group === selectedRecipient.blood_group
                );

                renderCompatibleUnits(compatibleUnits);
            }
        } catch (err) {
            console.error('Failed to fetch blood inventory:', err);
            bloodSelectionList.innerHTML = `
                <div style="padding: 15px; text-align: center; color: #ff4757;">
                    Error pulling inventory. Check server status.
                </div>
            `;
        }
    }

    /**
     * Render the filtered compatible blood units in Step 2
     */
    function renderCompatibleUnits(units) {
        bloodSelectionList.innerHTML = '';

        if (units.length === 0) {
            bloodSelectionList.innerHTML = `
                <div style="padding: 20px; text-align: center; color: var(--gold);">
                    ⚠️ NO COMPATIBLE UNITS AVAILABLE IN STOCK FOR GROUP ${selectedRecipient.blood_group}.<br/>
                    Please register new blood units in the main Dashboard first.
                </div>
            `;
            nextToStep3Btn.disabled = true;
            return;
        }

        units.forEach(unit => {
            const item = document.createElement('div');
            item.className = 'selection-item';
            if (selectedUnit && selectedUnit.unit_id === unit.unit_id) {
                item.classList.add('selected');
            }

            // Expiry status check
            const expDate = new Date(unit.expiry_date);
            const today = new Date();
            const daysLeft = Math.ceil((expDate - today) / (1000 * 60 * 60 * 24));
            let expiryWarning = `<span style="color: var(--cream-dim);">${daysLeft} days remaining</span>`;
            if (daysLeft <= 7) {
                expiryWarning = `<span style="color: var(--gold); font-weight: bold;">⚠️ EXPIRING IN ${daysLeft} DAYS</span>`;
            }

            item.innerHTML = `
                <div>
                    <div style="font-weight: bold; font-size: 1.1rem;" class="text-gold">
                        Unit #${unit.unit_id} [${unit.component_type}]
                    </div>
                    <div style="font-size: 0.8rem; color: var(--cream-dim);">
                        Expires: ${unit.expiry_date} (${expiryWarning}) | Location: ${unit.storage_location || 'Main Fridge'}
                    </div>
                </div>
                <div style="text-align: right; display: flex; flex-direction: column; align-items: flex-end; gap: 4px;">
                    <span class="text-glow" style="font-weight: bold; font-size: 1.2rem;">${unit.volume_ml} ml</span>
                    <span style="font-size: 0.85rem; color: var(--cream-dim);">Donor: ${unit.donor_name || 'Anonymous'}</span>
                </div>
            `;

            // Click listener
            item.addEventListener('click', () => {
                const items = bloodSelectionList.querySelectorAll('.selection-item');
                items.forEach(i => i.classList.remove('selected'));

                selectedUnit = unit;
                item.classList.add('selected');
                nextToStep3Btn.disabled = false;
            });

            bloodSelectionList.appendChild(item);
        });
    }

    /**
     * Step 2 back to Step 1
     */
    backToStep1Btn.addEventListener('click', () => {
        step2Visual.classList.remove('active');
        step1Visual.classList.remove('completed');
        step1Visual.classList.add('active');

        step2Content.style.display = 'none';
        step1Content.style.display = 'block';

        selectedUnit = null;
        nextToStep3Btn.disabled = true;
    });

    /**
     * Step 2 to Step 3 Navigation
     */
    nextToStep3Btn.addEventListener('click', () => {
        if (!selectedRecipient || !selectedUnit) return;

        // Visual step indicators update
        step2Visual.classList.remove('active');
        step2Visual.classList.add('completed');
        step3Visual.classList.add('active');

        // Toggle content views
        step2Content.style.display = 'none';
        step3Content.style.display = 'block';

        // Update Step 3 confirmation details
        confirmRecipientText.innerHTML = `
            <span style="color: var(--wine-glow);">${selectedRecipient.full_name}</span> (ID: ${selectedRecipient.recipient_id})<br/>
            Blood Group: <strong class="text-gold">${selectedRecipient.blood_group}</strong> | Urgency: ${selectedRecipient.urgency}<br/>
            Ward: ${selectedRecipient.ward || 'N/A'} | Attending MD: ${selectedRecipient.attending_doctor || 'N/A'}
        `;

        confirmUnitText.innerHTML = `
            Unit #${selectedUnit.unit_id} [${selectedUnit.component_type}] | Volume: <strong class="text-glow">${selectedUnit.volume_ml} ml</strong><br/>
            Blood Group: <strong class="text-gold">${selectedUnit.blood_group}</strong> | Location: ${selectedUnit.storage_location || 'Main Fridge'}<br/>
            Collection Date: ${selectedUnit.collection_date} | Expiration: ${selectedUnit.expiry_date}
        `;

        dispenseNotes.value = `Authorized blood transfusion matching recipient ${selectedRecipient.full_name} (${selectedRecipient.blood_group}) with Unit #${selectedUnit.unit_id}.`;
    });

    /**
     * Step 3 back to Step 2
     */
    backToStep2Btn.addEventListener('click', () => {
        step3Visual.classList.remove('active');
        step2Visual.classList.remove('completed');
        step2Visual.classList.add('active');

        step3Content.style.display = 'none';
        step2Content.style.display = 'block';
    });

    /**
     * Submit/Execute Transfusion Dispensation (POST Transaction)
     */
    dispenseForm.addEventListener('submit', async (e) => {
        e.preventDefault();

        if (!selectedRecipient || !selectedUnit) return;

        const payload = {
            unit_id: parseInt(selectedUnit.unit_id),
            recipient_id: parseInt(selectedRecipient.recipient_id),
            transaction_type: 'Dispense',
            status: 'Completed',
            notes: dispenseNotes.value.trim()
        };

        // UI blocking
        executeDispenseBtn.disabled = true;
        executeDispenseBtn.innerText = 'Dispensing...';

        try {
            const response = await apiRequest('/api/transactions', {
                method: 'POST',
                body: JSON.stringify(payload)
            });

            if (response && response.ok) {
                // Flash success, trigger updates and reset
                alert(`SUCCESS: Blood Unit #${selectedUnit.unit_id} has been dispensed to patient ${selectedRecipient.full_name}.`);
                
                // Clear selection states & resets UI
                resetWizard();
                
                // Refresh historical ledger logs
                await fetchTransactions();

                // Trigger real-time inventory updates on dashboard & low-stock headers immediately
                if (typeof pollInventory === 'function') {
                    pollInventory();
                }
            } else {
                const err = await response.json();
                alert(`ERROR: ${err.error || 'Failed to dispense unit.'}`);
                executeDispenseBtn.disabled = false;
                executeDispenseBtn.innerHTML = `
                    <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                        <path d="M12 2v20M17 5H9.5a3.5 3.5 0 0 0 0 7h5a3.5 3.5 0 0 1 0 7H6"></path>
                    </svg>
                    Execute Dispensation
                `;
            }
        } catch (err) {
            console.error('Dispense failed:', err);
            alert('CRITICAL: Server rejected transfusion transaction. Verify connection.');
            executeDispenseBtn.disabled = false;
            executeDispenseBtn.innerHTML = `
                <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                    <path d="M12 2v20M17 5H9.5a3.5 3.5 0 0 0 0 7h5a3.5 3.5 0 0 1 0 7H6"></path>
                </svg>
                Execute Dispensation
            `;
        }
    });

    /**
     * Clear and reset the dispense wizard to default Step 1
     */
    function resetWizard() {
        selectedRecipient = null;
        selectedUnit = null;

        // Reset elements
        patientSearch.value = '';
        dispenseNotes.value = '';
        
        nextToStep2Btn.disabled = true;
        nextToStep3Btn.disabled = true;
        
        executeDispenseBtn.disabled = false;
        executeDispenseBtn.innerHTML = `
            <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
                <path d="M12 2v20M17 5H9.5a3.5 3.5 0 0 0 0 7h5a3.5 3.5 0 0 1 0 7H6"></path>
            </svg>
            Execute Dispensation
        `;

        // Toggle back step indicators
        step1Visual.className = 'wizard-step active';
        step2Visual.className = 'wizard-step';
        step3Visual.className = 'wizard-step';

        // Toggle back contents
        step1Content.style.display = 'block';
        step2Content.style.display = 'none';
        step3Content.style.display = 'none';

        // Reload recipient records
        fetchRecipients();
    }

    // Bind manual reset click
    resetWizardBtn.addEventListener('click', resetWizard);

    /**
     * Fetch and render transaction ledger
     */
    async function fetchTransactions() {
        try {
            const response = await apiRequest('/api/transactions');
            if (response && response.ok) {
                const logs = await response.json();
                renderTransactions(logs);
            }
        } catch (err) {
            console.error('Failed to load transaction ledger:', err);
        }
    }

    /**
     * Render transactions list in ledger table
     */
    function renderTransactions(logs) {
        transactionsTbody.innerHTML = '';

        if (logs.length === 0) {
            transactionsTbody.innerHTML = '<tr><td colspan="6" style="text-align: center; color: var(--cream-dim);">No transactions have been logged.</td></tr>';
            return;
        }

        logs.forEach(log => {
            const tr = document.createElement('tr');
            
            // Format dates slightly for better retro look
            let formattedDate = log.created_at;
            if (formattedDate.includes(' ')) {
                const parts = formattedDate.split(' ');
                formattedDate = `<div style="font-size:0.9rem;">${parts[0]}</div><div style="font-size:0.8rem; color:var(--cream-dim);">${parts[1]}</div>`;
            }

            // Status badge mapping
            let badgeClass = 'badge-dispensed';
            if (log.status === 'Pending') badgeClass = 'badge-normal';
            if (log.status === 'Cancelled') badgeClass = 'badge-expired';

            tr.innerHTML = `
                <td>TX-${log.transaction_id}</td>
                <td class="text-glow">${log.recipient_name || ('Pat #' + log.recipient_id)}</td>
                <td class="text-gold" style="font-weight: bold;">${log.blood_group}</td>
                <td>
                    <span style="font-weight: 500; font-family: var(--font-mono); font-size:1.1rem; text-transform: uppercase;">
                        ${log.transaction_type}
                    </span>
                    <div style="font-size:0.75rem; color:var(--cream-dim); max-width:180px; overflow:hidden; text-overflow:ellipsis; white-space:nowrap;" title="${log.notes || ''}">
                        ${log.notes || ''}
                    </div>
                </td>
                <td><span class="badge ${badgeClass}">${log.status}</span></td>
                <td>${formattedDate}</td>
            `;

            transactionsTbody.appendChild(tr);
        });
    }

    // Trigger initial load
    init();
});
